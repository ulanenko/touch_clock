/*
 * The settings' text entry screen: a title, one field and the on-screen keyboard over the
 * page, with Cancel and a confirm key. The Wi-Fi password (Join network) and the Home
 * Assistant broker fields use it. A password entry is masked and has the eye key; the same
 * screen can switch between the two (st_entry_set_password).
 *
 * The page under it is hidden while it is up. In Liquid Glass the entry's ground leaves out
 * what the page's opaque glass rows cover (they are normally drawn over it), so the rows of
 * a page left showing came through the keyboard.
 */
#include "ui/ui_settings_internal.h"

#include "assets/ui_assets/settings_assets.h"

#define ENTRY_KB_W 612

static lv_obj_t *button_label(lv_obj_t *button)
{
    uint32_t n = lv_obj_get_child_count(button);

    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *child = lv_obj_get_child(button, (int32_t)i);

        if (lv_obj_check_type(child, &lv_label_class)) {
            return child;
        }
    }
    return NULL;
}

static void eye_cb(lv_event_t *e)
{
    st_entry_t *entry = lv_event_get_user_data(e);

    entry->show_password = !entry->show_password;
    lv_textarea_set_password_mode(entry->field, !entry->show_password);
    kit_icon_set(lv_obj_get_child(entry->eye, 0), entry->show_password ? KIT_ICON_EYE_OFF : KIT_ICON_EYE);
}

void st_entry_build(clock_ui_context_t *ctx, st_entry_t *entry, const st_entry_opts_t *opts)
{
    const ui_skin_t *sk = ui_skin();
    lv_obj_t *root;
    lv_obj_t *box;
    lv_obj_t *b;
    lv_obj_t *label;
    int32_t kb_y;
    int32_t kb_h;
    int32_t field_y;

    memset(entry, 0, sizeof(*entry));
    root = lv_obj_create(ui_chrome_root(ctx));
    lv_obj_remove_style_all(root);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(root, KIT_SCREEN, KIT_SCREEN);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(root, sk->bg, 0);
    lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
    entry->root = root;

    if (ui_skin_is_instrument()) {
        box = st_hbox(root, 8);
        lv_obj_align(box, LV_ALIGN_TOP_MID, 0, 40);
        entry->eyebrow_lock = kit_icon_small(box, KIT_ICON_LOCK, sk->label);
        st_label(ctx, box, KIT_TEXT_LABEL, opts->eyebrow);
        field_y = 150;
        kb_y = 240;
        kb_h = 4 * 64 + 18;
    } else if (ui_skin_is_orbit()) {
        field_y = 124;
        kb_y = 224;
        kb_h = 4 * 64 + 24;
    } else {
        label = st_label(ctx, root, KIT_TEXT_LABEL, opts->eyebrow);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 50);
        field_y = 132;
        kb_y = 226;
        kb_h = 4 * 70 + 18;
    }

    entry->title = kit_label(root, KIT_TEXT_TITLE, "");
    lv_obj_set_width(entry->title, ui_skin_is_orbit() ? 380 : 440);
    lv_label_set_long_mode(entry->title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(entry->title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(entry->title, LV_ALIGN_TOP_MID, 0, ui_skin_is_instrument() ? 68 : ui_skin_is_orbit() ? 56 : 80);

    if (ui_skin_is_instrument() && opts->meta) {
        entry->meta = kit_label(root, KIT_TEXT_CAPTION, "");
        lv_obj_set_style_text_color(entry->meta, sk->text_2, 0);
        lv_obj_align(entry->meta, LV_ALIGN_TOP_MID, 0, 112);
    }

    entry->field = lv_textarea_create(root);
    kit_style_field(entry->field);
    lv_textarea_set_one_line(entry->field, true);
    lv_textarea_set_password_mode(entry->field, true);
    lv_textarea_set_max_length(entry->field, 64);
    lv_obj_add_state(entry->field, LV_STATE_FOCUSED);
    lv_obj_remove_flag(entry->field, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    st_keep_gestures(entry->field);
    entry->pad_left = lv_obj_get_style_pad_left(entry->field, 0);
    entry->pad_right = lv_obj_get_style_pad_right(entry->field, 0);

    if (ui_skin_is_instrument()) {
        lv_obj_set_width(entry->field, 364);
        lv_obj_set_pos(entry->field, 136, field_y);
        entry->eye = kit_round_button(root, KIT_BUTTON_SECONDARY, KIT_ICON_EYE, 72);
        lv_obj_set_style_radius(entry->eye, sk->radius_s, 0);
        lv_obj_set_pos(entry->eye, 512, field_y);
    } else {
        int32_t w = ui_skin_is_orbit() ? 520 : 420;
        int32_t h;

        lv_obj_set_width(entry->field, w);
        lv_obj_update_layout(entry->field);
        h = lv_obj_get_height(entry->field);
        lv_obj_set_pos(entry->field, (KIT_SCREEN - w) / 2, field_y);
        lv_obj_set_style_pad_right(entry->field, 80, 0);
        if (ui_skin_is_atelier()) {
            entry->field_lock = kit_icon_small(root, KIT_ICON_LOCK, sk->text_3);
            lv_obj_set_style_pad_left(entry->field, 60, 0);
            lv_obj_set_pos(entry->field_lock, (KIT_SCREEN - w) / 2 + 26, field_y + (h - 22) / 2);
        }
        entry->eye = kit_round_button(root, KIT_BUTTON_QUIET, KIT_ICON_EYE, 56);
        lv_obj_set_style_bg_opa(entry->eye, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(entry->eye, ui_skin_is_orbit() ? sk->well : sk->raised, 0);
        lv_obj_set_style_border_width(entry->eye, 0, 0);
        lv_obj_set_style_image_recolor(lv_obj_get_child(entry->eye, 0), ui_skin_is_orbit() ? sk->text : sk->value, 0);
        lv_obj_set_pos(entry->eye, (KIT_SCREEN + w) / 2 - 56 - (h - 56) / 2, field_y + (h - 56) / 2);
    }
    lv_obj_add_event_cb(entry->eye, eye_cb, LV_EVENT_CLICKED, entry);
    entry->password = true;

    entry->keyboard = lv_keyboard_create(root);
    kit_style_keyboard(entry->keyboard);
    lv_obj_set_size(entry->keyboard, ENTRY_KB_W, kb_h);
    lv_obj_set_pos(entry->keyboard, (KIT_SCREEN - ENTRY_KB_W) / 2, kb_y);
    lv_keyboard_set_textarea(entry->keyboard, entry->field);
    lv_obj_add_event_cb(entry->keyboard, opts->on_confirm, LV_EVENT_READY, ctx);
    st_keep_gestures(entry->keyboard);

    if (ui_skin_is_orbit()) {
        static const int32_t xs[2] = {232, 392};

        for (int i = 0; i < 2; i++) {
            b = kit_round_button(root, i == 0 ? KIT_BUTTON_SECONDARY : KIT_BUTTON_PRIMARY,
                                 i == 0 ? KIT_ICON_CLOSE : KIT_ICON_NONE, 96);
            lv_obj_set_pos(b, xs[i], kb_y + kb_h + 14);
            if (i == 1) {
                lv_obj_center(st_image(b, &ui_settings_arrow_36, sk->accent_text));
            }
            lv_obj_add_event_cb(b, i == 0 ? opts->on_cancel : opts->on_confirm, LV_EVENT_CLICKED, ctx);
            label = st_label(ctx, root, KIT_TEXT_LABEL, i == 0 ? ST_ID(L10N_CANCEL) : opts->confirm);
            lv_obj_set_width(label, 150);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(label, xs[i] + 48 - 75, kb_y + kb_h + 14 + 100);
            if (i == 1) {
                lv_obj_set_style_text_color(label, sk->text, 0);
            }
        }
    } else {
        int32_t w = ui_skin_is_instrument() ? 216 : 180;

        box = st_hbox(root, 16);
        lv_obj_align(box, LV_ALIGN_TOP_MID, 0, kb_y + kb_h + (ui_skin_is_instrument() ? 16 : 22));
        b = kit_button(box, KIT_BUTTON_SECONDARY, KIT_ICON_NONE, "");
        st_bind(ctx, button_label(b), ST_ID(L10N_CANCEL));
        lv_obj_set_size(b, w, 72);
        lv_obj_add_event_cb(b, opts->on_cancel, LV_EVENT_CLICKED, ctx);
        b = kit_button(box, KIT_BUTTON_PRIMARY, KIT_ICON_NONE, "");
        st_bind(ctx, button_label(b), opts->confirm);
        lv_obj_set_size(b, w, 72);
        lv_obj_add_event_cb(b, opts->on_confirm, LV_EVENT_CLICKED, ctx);
    }
    lv_obj_remove_flag(root, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

void st_entry_set_password(st_entry_t *entry, bool password)
{
    entry->password = password;
    entry->show_password = false;
    lv_textarea_set_password_mode(entry->field, password);
    kit_icon_set(lv_obj_get_child(entry->eye, 0), KIT_ICON_EYE);
    kit_show(entry->eye, password);
    kit_show(entry->eyebrow_lock, password);
    kit_show(entry->field_lock, password);
    if (ui_skin_is_instrument()) {
        /* Without the eye key the field takes its place. */
        lv_obj_set_width(entry->field, password ? 364 : 448);
    } else {
        lv_obj_set_style_pad_right(entry->field, password ? 80 : entry->pad_right, 0);
        if (ui_skin_is_atelier()) {
            lv_obj_set_style_pad_left(entry->field, password ? 60 : entry->pad_left, 0);
        }
    }
}

void st_entry_show(st_entry_t *entry, lv_obj_t *under, const char *title, const char *text, const char *placeholder,
                   lv_keyboard_mode_t mode)
{
    if (entry->under != NULL && entry->under != under) {
        kit_show(entry->under, true);
    }
    entry->under = under;
    kit_label_set_text(entry->title, title != NULL ? title : "");
    lv_textarea_set_placeholder_text(entry->field, placeholder != NULL ? placeholder : "");
    lv_textarea_set_text(entry->field, text != NULL ? text : "");
    lv_keyboard_set_mode(entry->keyboard, mode);
    kit_show(entry->root, true);
    lv_obj_move_foreground(entry->root);
    kit_show(under, false);
}

void st_entry_hide(st_entry_t *entry)
{
    if (entry->field != NULL) {
        lv_textarea_set_text(entry->field, "");
    }
    kit_show(entry->root, false);
    kit_show(entry->under, true);
    entry->under = NULL;
}
