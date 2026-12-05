int main()
{
    HAL_Init();
    SystemClock_Config();

    Board::init();
    Pager pager;
    pager.init();

    for (;;) {
        pager.pollEncoder();
        pager.pollRadio();
        pager.processAudioBuffers();
        pager.processEvents();
        pager.updateDisplayIfNeeded();
    }
}