#include "VoiceScreen.h"
#include <cstdio>
#include <cstring>

static_assert(Microphone::BLOCK_SAMPLES == Speaker::BLOCK_SAMPLES,
    "block sizes differ");

void VoiceScreen::enter()
{
    state = State::Menu;
    menuRow = 0;
    draw();
}

bool VoiceScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (state == State::Menu) return false;
        if (state == State::Outgoing || state == State::Inbox || state == State::Saved)
        {
            state = State::Menu;
            draw();
            return true;
        }
        if (state == State::Sending)
        {
            state = State::Saved; // передача продолжится в фоне
            inboxContext = false;
            draw();
            return true;
        }
        stop();
        return true;
    }

    if (state == State::Menu)
    {
        if (event == Input::Event::Left || event == Input::Event::Right)
            menuRow = (menuRow + (event == Input::Event::Right ? 1 : MENU_ITEMS - 1)) % MENU_ITEMS;
        else if (event == Input::Event::Push || event == Input::Event::Confirm)
            openSelected();
    }
    else if (event == Input::Event::Push)
    {
        if ((state == State::Outgoing || state == State::Saved) && !service.busy())
            startRecording();
        else if (state == State::Recording) startEncoding();
        else if (state == State::Playing) stop();
        else if (state == State::Inbox && service.hasVoice()) startDecoding(true);
    }
    else if (event == Input::Event::Confirm)
    {
        if (state == State::Outgoing || state == State::Saved) sendLocal();
        else if (state == State::Inbox && service.hasVoice()) startDecoding(true);
    }
    else if (event == Input::Event::Left &&
             (state == State::Outgoing || state == State::Saved) && encodedReady)
    {
        if (pcmLocal) startPlayback();
        else startDecoding(false);
    }
    draw();
    return true;
}

void VoiceScreen::openSelected()
{
    if (menuRow == 0)
    {
        inboxContext = false;
        state = encodedReady ? State::Saved : State::Outgoing;
    }
    else
    {
        inboxContext = true;
        state = State::Inbox;
    }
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
        const uint32_t started = HAL_GetTick();
        codec2_encode(codec, encoded + encodedFrames * PagerProtocol::VOICE_BYTES_PER_FRAME,
                      recording[encodedFrames]);
        const uint32_t elapsed = HAL_GetTick() - started;
        encodeTotalMs += elapsed;
        if (elapsed > encodeMaxMs) encodeMaxMs = elapsed;
        encodedFrames++;
        if (encodedFrames >= length)
        {
            destroyCodec();
            encodedReady = true;
            pcmLocal = true;
            inboxContext = false;
            state = State::Saved;
            draw();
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
        inboxContext = false;
        state = State::Saved;
        draw();
    }

    if (HAL_GetTick() - lastDraw >= 180) draw();
}

void VoiceScreen::startRecording()
{
    discardMicrophone();
    speaker.clear();
    length = position = playLength = encodedFrames = 0;
    encodeTotalMs = encodeMaxMs = 0;
    encodedReady = false;
    pcmLocal = true;
    inboxContext = false;
    state = State::Recording;
    draw();
}

void VoiceScreen::startEncoding()
{
    if (length == 0)
    {
        state = State::Outgoing;
        draw();
        return;
    }
    codec = codec2_create(CODEC2_MODE_2400);
    if (codec == nullptr)
    {
        state = State::Outgoing;
        draw();
        return;
    }
    encodedFrames = 0;
    encodeTotalMs = encodeMaxMs = 0;
    state = State::Encoding;
    draw();
}

void VoiceScreen::startPlayback()
{
    if (!encodedReady || length == 0 || !pcmLocal) return;
    inboxContext = false;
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
    inboxContext = remote;
    if (remote)
    {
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
        inboxContext = false;
        state = State::Sending;
        draw();
    }
}

void VoiceScreen::stop()
{
    speaker.clear();
    destroyCodec();
    if (inboxContext) state = State::Inbox;
    else state = encodedReady ? State::Saved : State::Outgoing;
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
    if (state == State::Menu) drawMenu();
    else if (state == State::Inbox) drawInbox();
    else drawWorkflow();
}

void VoiceScreen::drawMenu()
{
    display.clear();
    display.drawTextCentered(11, "VOICE MESSAGE");
    display.drawLine(0, 15, Display::WIDTH - 1, 15);
    display.drawText(8, 31, menuRow == 0 ? "> Outgoing" : "  Outgoing");
    display.drawText(8, 47, menuRow == 1 ? "> Inbox" : "  Inbox");
    if (service.hasVoice()) display.drawText(76, 47, "*");
    display.drawTextCentered(63, service.status());
    display.requestSend();
}

void VoiceScreen::drawInbox()
{
    display.clear();
    display.drawTextCentered(11, "VOICE INBOX");
    display.drawLine(0, 15, Display::WIDTH - 1, 15);

    const uint32_t progress = service.incomingProgress();
    if (progress > 0 && progress < 100)
    {
        char line[24];
        std::snprintf(line, sizeof(line), "Receiving %lu%%",
                      static_cast<unsigned long>(progress));
        display.drawTextCentered(29, line);
        display.drawProgressBar(2, 36, 124, 12, static_cast<int>(progress));
    }
    else if (service.hasVoice())
    {
        char line[28];
        std::snprintf(line, sizeof(line), "From:%u  %lu s",
                      static_cast<unsigned>(service.voiceSource()),
                      static_cast<unsigned long>(service.voiceInfo().frames / BLOCKS_PER_SECOND));
        display.drawTextCentered(29, line);
        display.drawTextCentered(45, "Push/OK: play");
    }
    else
    {
        display.drawTextCentered(32, "INBOX EMPTY");
    }
    display.drawTextCentered(63, "Back: menu");
    display.requestSend();
}

void VoiceScreen::drawWorkflow()
{
    const char* title = "VOICE OUTGOING";
    const char* hint = "Push:record Back:menu";
    uint32_t current = 0;
    uint32_t total = MAX_BLOCKS;
    char details[32];
    char counters[32] = "";
    std::snprintf(details, sizeof(details), "%s", service.status());

    if (state == State::Recording)
    {
        title = "RECORDING TO RAM";
        hint = "Push: stop+save";
        current = length;
        std::snprintf(details, sizeof(details), "Drop:%lu",
                      static_cast<unsigned long>(microphone.getDroppedBlocks()));
    }
    else if (state == State::Encoding)
    {
        title = "SAVING / CODEC2";
        hint = "Please wait";
        current = encodedFrames;
        total = length;
        std::snprintf(details, sizeof(details), "Frame:%lu max:%lu ms",
                      static_cast<unsigned long>(encodedFrames ? encodeTotalMs / encodedFrames : 0),
                      static_cast<unsigned long>(encodeMaxMs));
    }
    else if (state == State::Saved)
    {
        title = "OUTBOX - SAVED";
        if (std::strcmp(service.status(), "TX failed") == 0) title = "TX FAILED - SAVED";
        else if (std::strcmp(service.status(), "Voice delivered") == 0)
            title = "DELIVERED + SAVED";
        hint = service.busy() ? "Wait for TX" : "OK:send Push:new";
        current = total = length;
        const uint32_t average = encodedFrames ? encodeTotalMs / encodedFrames : 0;
        std::snprintf(details, sizeof(details), "C2 avg:%lu max:%lu ms",
                      static_cast<unsigned long>(average),
                      static_cast<unsigned long>(encodeMaxMs));
    }
    else if (state == State::Playing)
    {
        title = pcmLocal ? "PLAY OUTGOING" : "PLAY INCOMING";
        hint = "Push: stop";
        current = position;
        total = playLength;
    }
    else if (state == State::DecodingLocal || state == State::DecodingRemote)
    {
        title = state == State::DecodingRemote ? "DECODING INBOX" : "DECODING OUTBOX";
        hint = "Please wait";
        current = decodePosition;
        total = decodeTotal;
    }
    else if (state == State::Sending)
    {
        title = "SENDING VOICE";
        current = service.outgoingProgress();
        total = 100;
        std::snprintf(counters, sizeof(counters), "P:%lu A:%lu E:%lu",
                      static_cast<unsigned long>(service.transmittedPackets()),
                      static_cast<unsigned long>(service.receivedAcks()),
                      static_cast<unsigned long>(service.transmitErrors()));
        hint = counters;
    }

    char time[28];
    if (state == State::Sending)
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
    display.drawTextCentered(55, details);
    display.drawTextCentered(63, hint);
    display.requestSend();
}
