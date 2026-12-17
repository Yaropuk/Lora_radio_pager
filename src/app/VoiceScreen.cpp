#include "VoiceScreen.h"
#include <cstdio>
#include <cstring>

static_assert(Microphone::BLOCK_SAMPLES == Speaker::BLOCK_SAMPLES,
    "block sizes differ");

void VoiceScreen::enter()
{
    if (state != State::Sending) state = State::Idle;
    draw();
}

bool VoiceScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (state == State::Idle) return false;
        if (state == State::Sending)
        {
            state = State::Idle; // передача продолжится в фоне
            draw();
            return true;
        }
        stop();
    }
    else if (event == Input::Event::Push)
    {
        if (state == State::Idle && !service.busy()) startRecording();
        else if (state == State::Recording) startEncoding();
        else if (state == State::Playing) stop();
    }
    else if (event == Input::Event::Confirm && state == State::Idle)
    {
        sendLocal();
    }
    else if (event == Input::Event::Right && state == State::Idle && service.hasVoice())
    {
        startDecoding(true);
    }
    else if (event == Input::Event::Left && state == State::Idle && length > 0)
    {
        if (pcmLocal) startPlayback();
        else startDecoding(false);
    }
    return true;
}

void VoiceScreen::update()
{
    if (state == State::Recording)
    {
        while (length < MAX_BLOCKS && microphone.read(recording[length])) length++;
        if (length >= MAX_BLOCKS) startEncoding();
    }
    else
    {
        discardMicrophone();
    }

    if (state == State::Encoding && codec != nullptr)
    {
        codec2_encode(codec, encoded + encodedFrames * PagerProtocol::VOICE_BYTES_PER_FRAME,
                      recording[encodedFrames]);
        encodedFrames++;
        if (encodedFrames >= length)
        {
            destroyCodec();
            encodedReady = true;
            pcmLocal = true;
            startPlayback();
        }
    }
    else if (state == State::DecodingLocal || state == State::DecodingRemote)
    {
        const bool remote = state == State::DecodingRemote;
        const uint8_t* source = remote ? remoteEncoded : encoded;
        codec2_decode(codec, recording[decodePosition],
                      source + decodePosition * PagerProtocol::VOICE_BYTES_PER_FRAME);
        decodePosition++;
        if (decodePosition >= decodeTotal)
        {
            destroyCodec();
            playLength = decodeTotal;
            pcmLocal = !remote;
            position = 0;
            state = State::Playing;
            draw();
        }
    }
    else if (state == State::Playing)
    {
        while (position < playLength && speaker.write(recording[position])) position++;
        if (position >= playLength && speaker.isIdle()) stop();
    }
    else if (state == State::Sending && !service.busy())
    {
        state = State::Idle;
        draw();
    }

    if (state != State::Idle && HAL_GetTick() - lastDraw >= 150) draw();
}

void VoiceScreen::startRecording()
{
    discardMicrophone();
    speaker.clear();
    length = position = playLength = encodedFrames = 0;
    encodedReady = false;
    pcmLocal = true;
    state = State::Recording;
    draw();
}

void VoiceScreen::startEncoding()
{
    if (length == 0)
    {
        state = State::Idle;
        draw();
        return;
    }
    codec = codec2_create(CODEC2_MODE_2400);
    if (codec == nullptr)
    {
        state = State::Idle;
        return;
    }
    encodedFrames = 0;
    state = State::Encoding;
    draw();
}

void VoiceScreen::startPlayback()
{
    if (length == 0 || !pcmLocal) return;
    position = 0;
    playLength = length;
    state = State::Playing;
    draw();
}

void VoiceScreen::startDecoding(bool remote)
{
    if (codec != nullptr) destroyCodec();
    codec = codec2_create(CODEC2_MODE_2400);
    if (codec == nullptr) return;
    decodePosition = 0;
    decodeTotal = remote ? service.voiceInfo().frames : encodedFrames;
    if (decodeTotal == 0 || decodeTotal > MAX_BLOCKS || (remote && !service.hasVoice()))
    {
        destroyCodec();
        return;
    }
    speaker.clear();
    if (remote)
    {
        // Сервис может начать приём следующего сообщения во время декодирования.
        std::memcpy(remoteEncoded, service.voiceData(),
                    decodeTotal * PagerProtocol::VOICE_BYTES_PER_FRAME);
    }
    state = remote ? State::DecodingRemote : State::DecodingLocal;
    draw();
}

void VoiceScreen::sendLocal()
{
    if (!encodedReady || encodedFrames == 0 || service.busy()) return;
    PagerProtocol::VoiceInfo info;
    info.frames = static_cast<uint16_t>(encodedFrames);
    info.durationMs = encodedFrames * 20;
    info.bytes = encodedFrames * PagerProtocol::VOICE_BYTES_PER_FRAME;
    info.crc32 = PagerProtocol::crc32(encoded, info.bytes);
    if (service.sendVoice(encoded, info))
    {
        state = State::Sending;
        draw();
    }
}

void VoiceScreen::stop()
{
    speaker.clear();
    destroyCodec();
    state = State::Idle;
    draw();
}

void VoiceScreen::destroyCodec()
{
    if (codec != nullptr)
    {
        codec2_destroy(codec);
        codec = nullptr;
    }
}

void VoiceScreen::discardMicrophone()
{
    int16_t block[Microphone::BLOCK_SAMPLES];
    while (microphone.read(block)) {}
}

void VoiceScreen::draw()
{
    lastDraw = HAL_GetTick();
    const char* title = "VOICE MESSAGE";
    const char* hint = service.hasVoice() ? "Push:rec >:RX OK:send" : "Push:rec OK:send";
    uint32_t current = 0;
    uint32_t total = MAX_BLOCKS;

    if (state == State::Recording)
    {
        title = "RECORDING";
        hint = "Push: stop+encode";
        current = length;
    }
    else if (state == State::Encoding)
    {
        title = "ENCODING C2";
        hint = "Please wait";
        current = encodedFrames;
        total = length;
    }
    else if (state == State::Playing)
    {
        title = pcmLocal ? "PLAY LOCAL" : "PLAY RECEIVED";
        hint = "Push: stop";
        current = position;
        total = playLength;
    }
    else if (state == State::DecodingLocal || state == State::DecodingRemote)
    {
        title = state == State::DecodingRemote ? "DECODING RX" : "DECODING LOCAL";
        hint = "Please wait";
        current = decodePosition;
        total = decodeTotal;
    }
    else if (state == State::Sending)
    {
        title = "SENDING VOICE";
        hint = service.status();
        current = service.outgoingProgress();
        total = 100;
    }
    else if (service.incomingProgress() > 0 && service.incomingProgress() < 100)
    {
        title = "RECEIVING VOICE";
        current = service.incomingProgress();
        total = 100;
    }

    char time[28];
    if (state == State::Sending || (state == State::Idle && total == 100))
        std::snprintf(time, sizeof(time), "%lu %%", static_cast<unsigned long>(current));
    else
        std::snprintf(time, sizeof(time), "%lu / %lu s",
            static_cast<unsigned long>(current / BLOCKS_PER_SECOND),
            static_cast<unsigned long>(total / BLOCKS_PER_SECOND));

    display.clear();
    display.drawTextCentered(11, title);
    display.drawLine(0, 15, Display::WIDTH - 1, 15);
    display.drawTextCentered(29, time);
    display.drawProgressBar(2, 34, 124, 12,
        total ? static_cast<int>(current * 100 / total) : 0);
    display.drawTextCentered(55, service.status());
    display.drawTextCentered(63, hint);
    display.requestSend();
}
