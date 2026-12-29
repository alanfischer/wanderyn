/* What of the physics runs from IWRAM (lite-godot's gba.ld), in place of its own list: with that, the ground's
   traces and the creatures' sight over it. */
*hull_walk.o(.text .text.*)
*(.text.*17heightfield_sweep*)
*(.text.*14field_plane_at*)
*(.text.*10sight_line*)
*(.text.*12sight_detail4line5above*)
*(.text.*9simulator*11trace_solidE*)
*(.text.*10lite_levelIN*11trace_solidE*)
*(.text.*7crowdedE*)
*(.text.*10lite_world5level5clearE*)
