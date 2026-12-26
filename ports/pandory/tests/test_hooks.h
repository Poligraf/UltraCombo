/* Host test builds only (-DUC_TEST). ULTRACOMBO_TEST_KEYS="frame:scancode:d;frame:scancode:u;..." pushes real SDL key
   events before the game's frame of that number ("m<tick>": the menu's passes, counted from its opening).
   ULTRACOMBO_TEST_STEP=1: the game's thread runs one frame a pass, so a run is exactly repeatable.
   ULTRACOMBO_TEST_END=frame prints the machine's state hash after that frame and leaves.
   ULTRACOMBO_TEST_SHOT=frame:file writes the window as XRGB and, as file.src, what went into the texture. */
static unsigned menu_ticks;
static void test_tick(void) {
    static const char *keys;
    static int first = 1;
    char where;
    unsigned t;
    int sc, used;
    char ud;
    if (first) { keys = getenv("ULTRACOMBO_TEST_KEYS"); first = 0; }
    menu_ticks = in_menu ? menu_ticks + 1 : 0;
    if (!in_menu && test_step) { /* the frame before has been made and shown: the machine stands */
        pthread_mutex_lock(&mu);
        int idle = !test_go;
        pthread_mutex_unlock(&mu);
        if (!idle) return;
        sound_sync();
        const char *end = getenv("ULTRACOMBO_TEST_END");
        if (end && frame_no >= (unsigned)atoi(end)) {
            hw.p1 = hw.p2 = 0xffffffffu;
            printf("frame %u hash %016llx\n", (unsigned)machine_frame(), (unsigned long long)state_hash());
            running = 0;
            return;
        }
    }
    unsigned f = frame_no + 1;
    if (in_menu || ((f & 31) == 0 && test_step)) printf("tick %u frame %u menu=%d sel=%d slot=%d scale=%d blood=%d dsw=%x p1=%08x p2=%08x\n", ticks, f - 1,
        in_menu, sel, cfg.state_slot, cfg.scale_mode, cfg.blood, hw.dsw, hw.p1, hw.p2);
    fflush(stdout);
    while (keys && *keys && sscanf(keys, "%c%u:%d:%c%n", &where, &t, &sc, &ud, &used) == 4) {
        if (where == 'm' ? !in_menu || t > menu_ticks : in_menu || t > f) break;
        SDL_Event e;
        SDL_zero(e);
        e.type = ud == 'd' ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.keysym.scancode = sc;
        SDL_PushEvent(&e);
        keys += used;
        if (*keys == ';') ++keys;
    }
}
static void test_allow(void) {
    pthread_mutex_lock(&mu);
    if (test_step) { test_go = 1; pthread_cond_broadcast(&cv); }
    pthread_mutex_unlock(&mu);
}
static FILE *test_file(const char *ext) {
    const char *s = getenv("ULTRACOMBO_TEST_SHOT");
    unsigned t;
    char p[500], q[520];
    if (!s || sscanf(s, "%u:%499s", &t, p) != 2 || (in_menu ? menu_ticks != 5 : frame_no != t)) return NULL;
    snprintf(q, sizeof q, "%s%s%s", p, in_menu ? ".menu" : "", ext);
    return fopen(q, "wb");
}
void test_shot(const uint32_t *pix, int pitch) {
    FILE *f = test_file(".src");
    if (!f) return;
    for (int y = 0; y < PIC_H; ++y) fwrite((const char *)pix + y * pitch, 4, PIC_W, f);
    fclose(f);
}
void test_shot_window(void) {
    FILE *f = test_file("");
    if (!f) return;
    uint32_t *b = malloc((size_t)(out_w * out_h) * 4);
    SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_XRGB8888, b, out_w * 4);
    fwrite(b, 4, (size_t)(out_w * out_h), f);
    fclose(f);
    free(b);
}
