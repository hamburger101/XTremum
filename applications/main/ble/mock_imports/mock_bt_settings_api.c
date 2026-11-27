// Same approach as applications/settings/bt_settings_app:
// the app is external and can't call private firmware functions, so the small
// bt_get_settings() / bt_set_settings() helpers are compiled into the app.
// They only send messages to the bt service, which applies the settings.
#include <applications/services/bt/bt_service/bt_settings_api.c>
