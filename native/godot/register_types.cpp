// The wanderyn extension: Wanderyn's own native code, shared with the GBA and calculator builds
// (native/src), for the Godot game. For now the story (WanderynStory).
#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "wanderyn_story.h"

using namespace godot;

static void initialize_wanderyn(ModuleInitializationLevel level) {
	if (level != MODULE_INITIALIZATION_LEVEL_SCENE)
		return;
	ClassDB::register_class<WanderynStory>();
}

static void uninitialize_wanderyn(ModuleInitializationLevel) {}

extern "C" {
GDExtensionBool GDE_EXPORT wanderyn_library_init(GDExtensionInterfaceGetProcAddress get_proc_address,
		GDExtensionClassLibraryPtr library, GDExtensionInitialization * initialization) {
	GDExtensionBinding::InitObject init(get_proc_address, library, initialization);
	init.register_initializer(initialize_wanderyn);
	init.register_terminator(uninitialize_wanderyn);
	init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init.init();
}
}
