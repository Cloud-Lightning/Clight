#include "LvglInput.hpp"

Status LvglInput::init(EventCallback callback)
{
    callback_ = callback;
#if CLIGHT_LVGL_INPUT_AVAILABLE
    indev_ = lv_indev_create();
    if (indev_ == nullptr) {
        return Status::Error;
    }
    lv_indev_set_type(indev_, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(indev_, &LvglInput::readCallback);
    lv_indev_set_user_data(indev_, this);
#endif
    return Status::Ok;
}

LvglButtonEvent LvglInput::popEvent()
{
    if (callback_ == nullptr) {
        return LvglButtonEvent::None;
    }
    return callback_();
}

#if CLIGHT_LVGL_INPUT_AVAILABLE
void LvglInput::readCallback(lv_indev_t *indev, lv_indev_data_t *data)
{
    auto *self = static_cast<LvglInput *>(lv_indev_get_user_data(indev));
    const LvglButtonEvent event = (self != nullptr) ? self->popEvent() : LvglButtonEvent::None;
    data->state = (event == LvglButtonEvent::None) ? LV_INDEV_STATE_RELEASED : LV_INDEV_STATE_PRESSED;
    switch (event) {
    case LvglButtonEvent::Next:
    case LvglButtonEvent::QuickNext:
        data->key = LV_KEY_NEXT;
        break;
    case LvglButtonEvent::Prev:
        data->key = LV_KEY_PREV;
        break;
    case LvglButtonEvent::Enter:
    case LvglButtonEvent::SystemMenu:
        data->key = LV_KEY_ENTER;
        break;
    case LvglButtonEvent::Back:
        data->key = LV_KEY_ESC;
        break;
    case LvglButtonEvent::None:
    default:
        data->key = 0;
        break;
    }
}
#endif
