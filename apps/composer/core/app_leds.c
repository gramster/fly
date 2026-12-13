/* LED frames: the main 8x16 pad frame (STEP lane grid, AUTOM, MIX).
 *
 * Moved verbatim out of main.c.  audio_priority_init() stays in main.c.
 */
#include "composer_internal.h"
#include "step_lane.h"
#include "ui_mod.h"
#if defined(COMPOSER_HW_DIAG) && (defined(LIBPLAY_BOARD_PLUS) || defined(LIBPLAY_BOARD_RT))
#include "hal_eve_bus_imx.h"
#endif

#ifdef SIM_BUILD
uint8_t g_sim_rgb[8][20][3];     /* last LED frame, read by the harness */
#endif

/* ------------------------------------------------------------------ LEDs --- */

/* Undo snapshot for a generator pass fired from the LED/control tick. */
UI_SIZE static void u1_gen_undo(void *user, const proj_pattern_t *pat)
{
    (void)user;
    if (pat) u3_push_undo_pat(g_track, pat, 0u, "GEN");
}

UI_SIZE void led_frame(void)
{
    /* Main-loop only.  Never kick an LED frame from the audio or SysTick
     * interrupt; libplay's frame start is not ISR-safe. */
    uint8_t rgb[8][20][3];
    int i, r, c;
    uint16_t sounding = 0;
#if defined(COMPOSER_HW_DIAG) && (defined(LIBPLAY_BOARD_PLUS) || defined(LIBPLAY_BOARD_RT))
    uint32_t panel_flags = 0u;
#endif

    g_u1.playing = (uint8_t)(g_playing != 0);
    g_u1.rec_recording = (uint8_t)(g_playing && g_u1.rec_armed &&
                                   !g_u1.step_rec_active &&
                                   g_u1.rec_count_in_remaining == 0u);
    g_u1.track = g_track;
    g_u1.track_type = track_type();
    g_u1.blink_phase = (uint8_t)((hal_millis() / 250u) & 1u);

    for (i = 0; i < (int)g_engine.max_voices; i++) {
        const engine_voice_t *v = &g_engine.voices[i];

        if (!v->active || v->retiring || v->owner >= 16) continue;
        sounding |= (uint16_t)(1u << v->owner);
    }
    g_u1.track_sounding_mask = sounding;

    if (proj_get() != g_ui_last_proj) {
        g_ui_last_proj = proj_get();
        project_v2_apply();
        /* The project's level, not the audibility-gated engine volume. */
        for (i = 0; i < 16; i++)
            g_u1_trk_base_vol[i] = proj_get()->track[i].level;
        g_led_dirty = 1u;
    }

    /* A generator track whose clip the control side grew fills again here
     * (the fill is not safe in the control interrupt). */
    for (i = 0; i < 16; i++) {
        if (!ses_live_take_refill(&g_ses, i)) continue;
        if (gen_board_refill(i, u2_active_pattern(i),
                             composer_is_sample_track(g_engine.tracks[i].type))) {
            u2_request_pat_sync(i);
            if (i == g_track) g_ui_sent_sig = 0;
            g_led_dirty = 1u;
        }
    }

    static uint32_t s_idle_gen;
    static uint16_t s_idle_sounding;
    static uint8_t s_idle_mode, s_idle_ov, s_idle_track, s_idle_tt;
    static uint8_t s_idle_blink, s_idle_rec, s_idle_srec, s_idle_valid;
    uint8_t cur_ov = (uint8_t)u4_active_overlay();
#if defined(COMPOSER_HW_DIAG) && (defined(LIBPLAY_BOARD_PLUS) || defined(LIBPLAY_BOARD_RT))
    /* Keep the status pads current even when the musical LED frame is idle.
     * A cold-boot display failure otherwise leaves only a black screen. */
    static uint32_t s_display_diag;
    static uint32_t s_panel_flags;
    static uint32_t s_prev_frames;
    hal_eve_cmd_status_t cmd;
    uint32_t gpiox = 0u, pwm = 0u, swap = 0u, cmd_read = 0u;
    uint32_t cmd_write = 0u, frames = 0u;
    uint32_t display_diag = (uint32_t)(g_display_ok != 0) |
        (hal_eve_bus_imx_status() << 1) | ((hal_eve_id & 0xffu) << 8) |
        ((hal_debug_video[0] & 0xffu) << 16) |
        ((hal_display_recoveries & 0xfu) << 24) |
        ((hal_display_failures & 0xfu) << 28);
    hal_eve_cmd_get_status(&cmd);
    if (g_display_ok && hal_eve_bus_imx_status() == 0u) {
        gpiox = hal_eve_read_reg(0x30209cu);
        pwm = hal_eve_read_reg(0x3020d4u);
        swap = hal_eve_read_reg(0x302054u);
        cmd_read = hal_eve_read_reg(0x3020f8u);
        cmd_write = hal_eve_read_reg(0x3020fcu);
        frames = hal_eve_read_reg(0x302004u);
    }
    panel_flags = (uint32_t)(g_ui_ok != 0) |
        ((uint32_t)(g_ui_sent_sig != 0u) << 1) |
        ((uint32_t)(ui_send_active() != 0) << 2) |
        ((uint32_t)(cmd.error != 0u) << 3) |
        ((uint32_t)(cmd.cmdb_ok != 0u) << 4) |
        ((uint32_t)(cmd.last_bytes != 0u) << 5) |
        ((uint32_t)(cmd.last_dl != 0u) << 6) |
        ((uint32_t)(cmd.faults != 0u) << 7) |
        ((uint32_t)(cmd.busy != 0u) << 8) |
        ((uint32_t)((gpiox & 0x8000u) != 0u) << 9) |
        ((uint32_t)(pwm != 0u) << 10) |
        ((uint32_t)(swap == 0u) << 11) |
        ((uint32_t)(cmd_read != 0xfffu) << 12) |
        ((uint32_t)(cmd_read == cmd_write) << 13) |
        ((uint32_t)(frames != s_prev_frames) << 14) |
        ((uint32_t)(hal_debug_stage == 0x51u) << 15);
    s_prev_frames = frames;
    if (display_diag != s_display_diag || panel_flags != s_panel_flags) {
        s_display_diag = display_diag;
        s_panel_flags = panel_flags;
        g_led_dirty = 1u;
    }
#if defined(LIBPLAY_BOARD_RT)
    static uint32_t s_audio_diag[5];
    const uint32_t current_audio_diag[5] = {
        hal_audio_codec_id, hal_audio_codec_rc, hal_audio_cb_count,
        hal_audio_underruns, g_core_cycles_per_us,
    };
    for (unsigned a = 0u; a < 5u; ++a) {
        if (s_audio_diag[a] != current_audio_diag[a]) {
            s_audio_diag[a] = current_audio_diag[a];
            g_led_dirty = 1u;
        }
    }
#endif
#endif

    if (!g_playing && !g_led_dirty && s_idle_valid &&
        s_idle_gen == g_led_inval_gen &&
        s_idle_sounding == sounding &&
        s_idle_mode == (uint8_t)g_u1.mode &&
        s_idle_ov == cur_ov &&
        s_idle_track == (uint8_t)g_track &&
        s_idle_tt == (uint8_t)g_u1.track_type &&
        s_idle_blink == g_u1.blink_phase &&
        s_idle_rec == (uint8_t)g_u1.rec_armed &&
        s_idle_srec == (uint8_t)g_u1.step_rec_active) {
        return;
    }

    if (g_u1.mode == UI_MODE_STEP &&
        u1_frame_screen() == FRAME_SCREEN_STEP) {
        const proj_pattern_t *pat = u2_active_pattern(g_track);
        uint32_t ph_tick = u2_track_play_tick(g_track);
        int is_sample = composer_is_sample_track(track_type());

        step_lane_enter(g_track, (proj_pattern_t *)pat);
        /* A committed mid-song handoff lands on the next page boundary. */
        if (gen_board_service(g_track, ph_tick, g_playing,
                              (proj_pattern_t *)pat, is_sample,
                              u1_gen_undo, NULL) >= 0) {
            if (pat) u2_request_pat_sync(g_track);
            g_ui_sent_sig = 0;
        }
        u1_step_window_sync();
        step_lane_publish(&g_u1, g_track, g_playing ? (int)ph_tick : -1);
    } else if (g_u1.mode == UI_MODE_AUTOM &&
               u1_frame_screen() == FRAME_SCREEN_AUTOM) {
        const proj_pattern_t *pat = u2_active_pattern(g_track);
        if (g_playing && pat && pat->length > 0u) {
            int st = composer_autom_col_ticks(&g_u1, pat);
            uint32_t rel = g_la.seq.tick % pat->length;
            int pg = (int)(rel / (uint32_t)(st * 16));
            int pc = composer_autom_page_count(&g_u1, pat);
            if (pg < 0) pg = 0;
            if (pg >= pc) pg = pc - 1;
            g_u1.page = pg;
            g_u1.page_count = pc;
        }
        composer_autom_sync_view(&g_u1, pat, g_la.seq.tick);
    }

    {
        u4_overlay_t cur_ov = u4_active_overlay();
        switch (cur_ov) {
        /* FX owns 18/R6 and MOD owns 19/R3, so each overlay lights its own
         * pad.  PROJECT has no pad; the five settings pages are ordinary
         * column 18 modes and light themselves. */
        case U4_OV_MASTER:   g_u1.active_col_ov = UI_COL_DEST_OV_FX; break;
        case U4_OV_MOD:      g_u1.active_col_ov = UI_COL_DEST_OV_MOD; break;
        default:             g_u1.active_col_ov = UI_COL_DEST_NONE; break;
        }
    }
    composer_render_leds(&g_u1, rgb);
    if (g_u1.mode == UI_MODE_SESSION || g_u1.mode == UI_MODE_SONG) {
        /* SESSION (both pages) and SONG own the 8x16 grid and T01-T16 with
         * the spec's pad grammar; cols 18/19 keep the frame's mode LEDs. */
        u4_sync_ui_ctx(0);
        ui_session_rgb(&g_ui_ctx, rgb);
    } else {
        u4_mode_ops_t mops;
        if (u4_mode_ops(g_u1.mode, u4_active_overlay(), &mops) && mops.leds) {
            uint8_t led8x16[8][16];
            memset(led8x16, 0, sizeof led8x16);
            u4_sync_ui_ctx(0);
            mops.leds(&g_ui_ctx, led8x16);
            for (r = 0; r < 8; r++) {
                for (c = 0; c < 16; c++) {
                    uint8_t lv = led8x16[r][c];
                    if (!ui_led_is_lit(lv) ||
                        (ui_led_is_blink(lv) && !g_u1.blink_phase)) {
                        rgb[r][c][0] = 0;
                        rgb[r][c][1] = 0;
                        rgb[r][c][2] = 0;
                    } else if (u4_active_overlay() == U4_OV_MOD) {
                        /* MOD's three-state grammar: dim white pin, solid
                         * red focused pin, dashed (blink) muted pin.  The
                         * page's LED bytes carry only the state bits; the
                         * track palette is not used on this screen. */
                        if (ui_led_is_bright(lv)) {
                            rgb[r][c][0] = 64;
                            rgb[r][c][1] = 0;
                            rgb[r][c][2] = 0;
                        } else {
                            rgb[r][c][0] = 26;
                            rgb[r][c][1] = 26;
                            rgb[r][c][2] = 26;
                        }
                    } else {
                        uint8_t tc[3];
                        composer_track_colour(ui_led_colour(lv), tc);
                        if (!ui_led_is_bright(lv)) {
                            tc[0] = (uint8_t)(tc[0] >> 2);
                            tc[1] = (uint8_t)(tc[1] >> 2);
                            tc[2] = (uint8_t)(tc[2] >> 2);
                        }
                        rgb[r][c][0] = tc[0];
                        rgb[r][c][1] = tc[1];
                        rgb[r][c][2] = tc[2];
                    }
                }
            }
        }
    }
#if defined(COMPOSER_HW_DIAG) && (defined(LIBPLAY_BOARD_PLUS) || defined(LIBPLAY_BOARD_RT))
    /* Top row: red/green readiness; four orange bus-status bits; eight blue
     * EVE ID bits (LSB first); green/red pixel clock; purple recoveries;
     * red recovery failures. These are diagnostics, not app control state. */
    for (c = 0; c < 16; c++)
        rgb[0][c][0] = rgb[0][c][1] = rgb[0][c][2] = 0u;
    rgb[0][0][g_display_ok ? 1 : 0] = 80u;
    for (c = 1; c <= 4; c++) {
        if (hal_eve_bus_imx_status() & (1u << (c - 1))) {
            rgb[0][c][0] = 80u;
            rgb[0][c][1] = 24u;
        }
    }
    for (c = 5; c <= 12; c++)
        if (hal_eve_id & (1u << (c - 5))) rgb[0][c][2] = 80u;
    rgb[0][13][hal_debug_video[0] == 9u ? 1 : 0] = 80u;
    if (hal_display_recoveries) {
        rgb[0][14][0] = 64u;
        rgb[0][14][2] = 64u;
    }
    if (hal_display_failures) rgb[0][15][0] = 80u;
    /* Row 2: green status bits 1..16. Fault/busy bits 4, 8, 9 are red.
     * Values come from the physical EVE registers and command sender, so a
     * black panel can be diagnosed without working screen text or USB. */
    for (c = 0; c < 16; c++) {
        if (panel_flags & (1u << c)) {
            rgb[1][c][c == 3 || c == 7 || c == 8 ? 0 : 1] = 80u;
        } else {
            rgb[1][c][0] = rgb[1][c][1] = rgb[1][c][2] = 0u;
        }
    }
    /* Row 3: mount result, five blue SD init stage bits, four red USDHC
     * command-error bits, then controller-ready and init-success status. */
    for (c = 0; c < 16; c++)
        rgb[2][c][0] = rgb[2][c][1] = rgb[2][c][2] = 0u;
    rgb[2][0][g_sd_mount_result == 0 ? 1 : 0] = 80u;
    for (c = 1; c <= 5; c++)
        if (hal_sd_init_sub & (1u << (c - 1))) rgb[2][c][2] = 80u;
    for (c = 6; c <= 9; c++)
        if (hal_sd_last_fail.code & (1u << (c - 6 + 16)))
            rgb[2][c][0] = 80u;
    if (hal_sd_ready()) rgb[2][10][1] = 80u;
    if (hal_sd_init_rc == 0u) rgb[2][11][1] = 80u;
#if defined(LIBPLAY_BOARD_RT)
    /* RT-only raw audio status. Row 4 blue is codec ID (expect A011), row
     * 5 red is error code, row 6 blue is the failed codec register. Row 7
     * green counts DMA audio callbacks and red counts underruns; row 8 blue
     * is measured core cycles/us, for a timing sanity check. */
    uint16_t audio_bits[5] = {
        (uint16_t)hal_audio_codec_id,
        (uint16_t)hal_audio_codec_rc,
        (uint16_t)(hal_audio_codec_rc >> 16),
        (uint16_t)hal_audio_underruns,
        (uint16_t)g_core_cycles_per_us,
    };
    for (c = 0; c < 16; c++) {
        for (r = 3; r < 8; r++)
            rgb[r][c][0] = rgb[r][c][1] = rgb[r][c][2] = 0u;
        if (audio_bits[0] & (1u << c)) rgb[3][c][2] = 80u;
        if (audio_bits[1] & (1u << c)) rgb[4][c][0] = 80u;
        if (audio_bits[2] & (1u << c)) rgb[5][c][2] = 80u;
        if (audio_bits[3] & (1u << c)) rgb[6][c][0] = 80u;
        if (hal_audio_cb_count >= (uint32_t)(c + 1)) rgb[6][c][1] = 80u;
        if (audio_bits[4] & (1u << c)) rgb[7][c][2] = 80u;
    }
#endif
#endif
#ifdef SIM_BUILD
    memcpy(g_sim_rgb, rgb, sizeof rgb);        /* the simulator reads the frame back */
#endif
    {
        static uint8_t s_prev[8][20][3] UI_SDRAM;
        static uint32_t s_prev_gen;
        uint32_t gen = g_led_inval_gen;
        int same = (s_prev_gen == gen && gen != 0u &&
                    memcmp(s_prev, rgb, sizeof rgb) == 0);

#ifndef SIM_BUILD
        if (hal_ws2812_busy()) return;
#endif
        s_idle_gen = g_led_inval_gen;
        s_idle_sounding = sounding;
        s_idle_mode = (uint8_t)g_u1.mode;
        s_idle_ov = cur_ov;
        s_idle_track = (uint8_t)g_track;
        s_idle_tt = (uint8_t)g_u1.track_type;
        s_idle_blink = g_u1.blink_phase;
        s_idle_rec = (uint8_t)g_u1.rec_armed;
        s_idle_srec = (uint8_t)g_u1.step_rec_active;
        s_idle_valid = 1u;
        g_led_dirty = 0u;
        if (same) return;
        memcpy(s_prev, rgb, sizeof rgb);
        s_prev_gen = gen;
    }
    hal_leds_clear();
    for (r = 0; r < 8; r++) {
        for (c = 0; c < 20; c++) {
            hal_leds_set_pad(r, c, rgb[r][c][0], rgb[r][c][1], rgb[r][c][2]);
        }
    }
    hal_leds_show();
}

uint32_t g_led_inval_gen = 1u;
uint8_t g_led_dirty = 1u;


void led_frame_invalidate(void)
{
    if (++g_led_inval_gen == 0u) g_led_inval_gen = 1u;
    g_led_dirty = 1u;
}
