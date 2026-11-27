#include "fm_scene.h"

// Generate scene on_enter handlers array
#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_enter,
void (*const fm_scene_on_enter_handlers[])(void*) = {
#include "fm_scene_config.h"
};
#undef ADD_SCENE

// Generate scene on_event handlers array
#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_event,
bool (*const fm_scene_on_event_handlers[])(void* context, SceneManagerEvent event) = {
#include "fm_scene_config.h"
};
#undef ADD_SCENE

// Generate scene on_exit handlers array
#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_exit,
void (*const fm_scene_on_exit_handlers[])(void* context) = {
#include "fm_scene_config.h"
};
#undef ADD_SCENE

// Initialize scene handlers configuration structure
const SceneManagerHandlers fm_scene_handlers = {
    .on_enter_handlers = fm_scene_on_enter_handlers,
    .on_event_handlers = fm_scene_on_event_handlers,
    .on_exit_handlers = fm_scene_on_exit_handlers,
    .scene_num = FmSceneNum,
};
