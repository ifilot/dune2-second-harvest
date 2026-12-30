"""The functions function_diff.py runs: a line for each, its name and then a
generator for each argument (none: every argument a random or edge integer).
The generators are in function_diff_world.py; 'a..b' is a range and 'a|b' a
choice."""
TABLE = """
# math.c, tile.c: positions, tiles, headings
Cardinal_To_Fixed
Fixed_To_Cardinal
Desired_Facing256
move_heading            pos 0..255 0..2000
position_add            pos pos
position_center         pos
position_distance       pos pos
position_heading        pos pos
position_make           i i
position_midpoint       pos pos
position_on_map         pos
position_pixel_x        pos
position_pixel_y        pos
position_swap_bytes     i i
position_tile           pos
position_tile_distance  pos pos
position_tile_x         pos
position_tile_y         pos
position_x              pos
position_y              pos
random_move             pos 0..600 0|1
tile_center             tile
tile_distance           tile tile
tile_heading            tile tile
tile_pack               i i
tile_x                  i
tile_y                  i
tile_pack_wrapped       i i
# randrang.c, path.c, link.c, fontsize.c, speed.c, menulist.c, clockbit.c
random_range            i i
path_neighbor           tile 0..7
path_turn               0..7 -4..4
object_pair             ref ref
speed_scale             0..2000 0..100 100..2000 0|1
menu_inside             0..320 0..200 0..160 0..100 100..320 50..200
clock_flag_clear        0..15 @clock_flags=0..255
clock_flag_set          0..15 @clock_flags=0..255
# refer.c
reference_index         ref
reference_kind          ref
reference_make          0..15 0..3
reference_make          unit 1
reference_make          struct 2
reference_make          tile 3
reference_object        ref
reference_position      ref
reference_structure     ref
reference_tile          ref
reference_unit          ref
reference_valid         ref
# pools and lists
house_allocate          house
house_get               house
house_remove            &house
house_reset
unit_allocate           0|0|7|30 utype house
unit_exists             house utype
unit_free               &unit
unit_get                0..101
unit_list_reset
unit_list_sort_pass
unit_recount
unit_team               &unit
structure_allocate      0..81 stype
structure_by_index      0..81
structure_free          &structure
structure_recount
structure_reset
team_allocate           team
team_create             house 0..4 0..3 0..3 1..6
team_get                team
team_recount
team_remove             &team
team_reset
team_join               &team &unit
team_leave              &unit
# level.c, structur.c
allied                  house house
house_alert             house
house_storage_update    house
missile_launch          tile @missile_unit=&unit
palace_activate         &structure
scenario_end_check      @clock_game_ticks=0..3000 @scenario.win_flags=0..15 @scenario.lose_flags=0..15
scenario_ended          @scenario.win_flags=0..15 @scenario.lose_flags=0..15 @clock_game_ticks=0..100000 @scenario_start_ticks=0 @credit_visible=0..6000 @player_house=0..2
scenario_won            @scenario.win_flags=0..15 @scenario.lose_flags=0..15 @player_house=0..2
structure_choose_product &structure
visibility_add          &unit house
visibility_clear        &unit house
object_clear_partner    &unit
object_has_partner      &unit
object_partner          &unit
object_set_partner      &unit ref
object_unpair           &unit
exit_tile               &structure 0|1
structure_can_upgrade   &structure @campaign_level=0..9
structure_cancel        &structure
structure_create        0|1|5|65535 stype house tile
structure_damage        &structure 0..1000 0
structure_death         &structure
structure_forget        &structure
structure_has_slab      stype house
structure_hp_max        house
structure_mask          house
structure_options       &structure
structure_place         &structure tile
structure_power         house
structure_priority      &unit &structure
structure_request       &structure 0..2
structure_retire        &structure
structure_reveal        &structure
structure_set_state     &structure -2..2
structure_site          tile stype
structure_stamp         &structure
structure_target        &unit 0..3
wall_connect            tile 0|1
structure_update_all
house_update_all
team_update_all
# map.c, mapview.c, select.c, stamp.c
Calculated_Cell         0..3 house
Cell_Building           tile
Cell_Object             tile
Cell_Unit               tile
Center_Map              tile
Create_Spice            tile 1..4
Facing_To_16            0..255
Facing_To_8             0..255
Find_Approach_Cell      ref ref
Get_Adjacent_Coord      pos 0..255
In_Radar                tile
In_Tactical             tile
In_View                 tile
Is_Mapped               tile
Map_Cell                tile house
Map_Ground_Clear_Handler &unit tile
Map_Ground_Enter_Handler &unit tile
Open_Special_Bloom      tile house
Refresh_Cell            tile 0..3 0|1
Search_For_Spice        tile 1..20 house
Sight_From              pos 1..6
Spice_Adjust            tile -200..200
Spice_Bloom             tile house
Terrain_Type            tile
Toggle_Radar            house
Unit_Mark               0..2 &unit
image_for_house         0..300 house
minimap_queue_add       tile
minimap_outline_move    tile 0|1
selection_mark          tile 0|1
selection_move          tile
selection_resize        0..4
tile_select             tile
view_scroll             0..7
image_stamp_cancel      tile
image_stamp_update
# unit.c, unitscr.c
choose_target           &unit 0..2
deviate                 &unit 0..100
find_carrier            utype house ref 0|1
harvester_ensure        house
linked_building         &unit
linked_unit             &unit
pick_tile               65..4030
place_unit              &unit onmap
prey_find               &unit
prey_score              &unit &unit
projectile_create       pos 18..24 house 1..200 ref
request_heading         &unit 0..255 0|1 0|1
step_cost               &unit tile 0..7
unit_access             &unit &structure
unit_begin_step         &unit
unit_blocked            &unit
unit_create             0 utype house pos 0..255
unit_damage             &unit 0..600 0|1
unit_deactivate         &unit
unit_deliver            house utype ref
unit_enter              &unit &structure
unit_home               &unit
unit_house              &unit
unit_move               &unit 0..300
unit_move_tick          &unit
unit_priority           &unit &unit
unit_recover            &unit 0..100
unit_remove             &unit
unit_reveal             &unit
unit_set_goal           &unit ref
unit_set_target         &unit ref
unit_speed              &unit 0..255
unit_store              &unit
unit_target             &unit 0..3
unit_turn               &unit 0|1
unit_untarget           &unit
path_price              tile 0..7 @script_unit=&unit
unit_set_action         &unit 0..13
unit_update_all
# score.c, stratmap.c, mentat and the rest with no file and no input
audio_effect_control    house
audio_voice_pump
credits_mark            0..10
fame_rank               0..30000
region_marked           0..27
region_mark             0..27 0|1
region_skip
region_hit
text_string             0..300
resource_noop
resource_slot           0..6
resource_slot_even      0..6
ui_list_mark_dirty
mouse_hide_in_window    0..20
mouse_show_from_window
window_clear
window_select           0..20
window_select_clear     0..20
window_geometry         0..20 0..320 0..200 1..320 1..200
window_paging_disable
window_paging_enable
clock_game_enable       0|1 @clock_flags=0..255
clock_ui_enable         0|1 @clock_flags=0..255
file_zero_long
file_descriptor         0..10
file_available_slots
purchase_restore
starport_price          0..2000
# the operations of the script interpreter
vm_house_harvester      &script:unit
vm_house_sound          &script:unit
vm_house_unit_create    &script:unit:small
script_ready            &script:unit
script_step             &script:unit
script_delay            &script:unit
vm_random_delay         &script:unit
vm_random_range         &script:unit
vm_scenario_number      &script:unit
vm_hint                 &script:unit
vm_distance             &script:unit
vm_edge_distance        &script:unit
vm_target_not_unit      &script:unit
vm_target_heading       &script:unit
vm_count_type           &script:unit
vm_target_index         &script:unit
vm_target_kind          &script:unit
vm_link_type            &script:unit
vm_sound                &script:unit
vm_find_spice           &script:unit
vm_usable               &script:unit
vm_other_owner          &script:unit
vm_building             &script:unit
vm_structure_linked     &script:structure
vm_structure_find_carrier &script:structure
vm_structure_deploy     &script:structure
vm_structure_find_target &script:structure
vm_structure_rotate_turret &script:structure
vm_structure_direction  &script:structure
vm_structure_unit_clear &script:structure
vm_structure_fire       &script:structure
vm_structure_voice      &script:structure
vm_structure_uncover    &script:structure
vm_structure_refine     &script:structure
vm_structure_explode    &script:structure
vm_structure_destroy    &script:structure
unit_unused             &script:unit
vm_priority             &script:unit
vm_choose               &script:unit
vm_unload               &script:unit
vm_pickup               &script:unit
vm_stop                 &script:unit
vm_speed                &script:unit
vm_wreck_image          &script:unit
vm_glide                &script:unit
vm_retire               &script:unit
vm_explode              &script:unit:small
vm_barrage              &script:unit
vm_fire                 &script:unit
vm_face                 &script:unit
vm_track                &script:unit
vm_direction            &script:unit
vm_destination          &script:unit
vm_aim                  &script:unit
vm_reorder              &script:unit:small
vm_default_order        &script:unit
vm_approach             &script:unit
vm_query                &script:unit
vm_path                 &script:unit
vm_reserve              &script:unit
vm_linked_load          &script:unit
vm_loaded               &script:unit
vm_stamp                &script:unit
vm_spawn                &script:unit
vm_request_carrier      &script:unit
vm_release_carrier      &script:unit
vm_available            &script:unit
vm_reveal               &script:unit
vm_harvest              &script:unit
vm_drop_check           &script:unit
vm_nearby               &script:unit
vm_idle                 &script:unit
vm_route_building       &script:unit
vm_deploy               &script:unit
vm_prey                 &script:unit
vm_reciprocal           &script:unit
vm_blink                &script:unit
house_unused            &script:structure
build_unused            &script:structure
build_get               &script:structure
build_set               &script:structure
team_unused             &script:team
team_members            &script:team:manned
team_minimum            &script:team:manned
team_target             &script:team:manned
team_recruit            &script:team:manned
team_centroid           &script:team:manned
team_formation          &script:team:manned:small
team_attack             &script:team:manned
team_strike             &script:team:manned
team_action             &script:team:manned:small
team_restore            &script:team:manned

# explosion records and stamps
effect_start            &stream onmap
effect_end              &effect 0..20
effect_terrain          &effect 0..20
effect_sound            &effect 0..20
effect_pulse            &effect 0..20
effect_trigger          &effect 0..20
effect_stamp            &effect 0|4
effect_x                &effect -64..64
effect_y                &effect -64..64
effect_restart          &effect 0..20
effect_stop             &effect 0..20
effect_delay            &effect 0..100
effect_random_delay     &effect 0..100
effect_image            &effect 0..300
effect_overlay          &effect 0..20
image_stamp_start       &stream onmap 0..6 0..5 1..10
image_stamp_fallback    &stamp 0..15
image_stamp_sound       &stamp 0..15
image_stamp_restart     &stamp 0..15
image_stamp_jump        &stamp 0..15
image_stamp_remove      &stamp 0..15
image_stamp_finish      &stamp 0..15
image_stamp_wait        &stamp 0..4095
image_stamp_overlay     &stamp 0..15
image_stamp_ground      &stamp 0..15
image_stamp_set_group   &stamp 1..10
Mark_Area               0..2 &effect
Map_Anim_Pickup_Handler &effect tile
Map_Anim_Down_Handler   &effect tile
Map_Anim_Redraw_Handler &effect tile
Map_Flyer_Off_Handler   &unit tile
Map_Flyer_Down_Handler  &unit tile
Map_Flyer_Refresh_Handler &unit tile
Map_Ground_Redraw_Handler &unit tile
# pathfinding, with the program's cost function of the current unit
find_path               tile tile &out 1..15 &func:path_price 255|256|1000 @script_unit=&unit
path_detour             tile &path -1|1 0..7 &func:path_price 255 @script_unit=&unit
path_reduce             &path &func:path_price 255 @script_unit=&unit
# iteration over the pools
unit_first              &cursor -1..5 -1..26
unit_next               &cursor
structure_first         &cursor -1..5 -1..18
structure_next          &cursor
team_first              &cursor -1..5
team_next               &cursor
house_first             &cursor
house_next              &cursor
# scripts
script_state_select_entry &script:unit 0..15
script_interrupt        &script:unit 0..15
structure_upgrade       &structure -1..2 0
structure_repair        &structure 0..2 0
# strings and buffers
scenario_house          s:Atreides|ordos|Harkonnen|Fremen|Sardaukar|Mercenary|Nobody|
scenario_unit           s:Trike|quad|Soldier|Harvester|Carryall|MCV|Launcher|Sandworm|nothing|
scenario_action         s:Guard|Attack|Move|Hunt|Area_Guard|Ambush|Harvest|nothing|
scenario_movement       s:Foot|Tracked|Harvester|Wheeled|Winged|Slither|nothing|
scenario_team_action    s:Normal|Staging|Flee|Kamikaze|Guard|nothing|
structure_type_by_name  s:Concrete|Windtrap|Refinery|Const_Yard|Outpost|nothing|
number_parse            s:12|-5|0|abc|65535|_7|1A|101 2..16
ini_get                 s:BASIC|MAP|UNITS|NONE s:Seed|Field|ID038|Lose_Flags|Name|No s:none &out 0..127 &ini
ini_number              s:BASIC|MAP|NONE s:Seed|Field|Lose_Flags|No i &ini
ini_write_number        s:BASIC|MAP|NEW s:Seed|Field|New i &ini
ini_write_string        s:BASIC|MAP|NEW s:Seed|Field|New s:value|12| &ini
ini_trim                s:__a__|abc|_|x_y__|
text_encode             &scratch &out
text_decode             &scratch &out
config_encode           &scratch
config_decode           &scratch
save_byte               &source &left i
save_word               &source &left i
save_long               &source &left i
save_block              &source &left &out 0..64
load_byte               &source &left
load_word               &source &left
load_long               &source &left
load_block              &source &left &out 0..64
# widgets
ui_widget_disable       &widget
ui_widget_enable        &widget
ui_widget_find          &widget 0..9
ui_widget_deselect      &widget 1..8
ui_widget_select        &widget 1..8
ui_list_append          &widget &item
ui_list_insert          &widget &item
ui_widget_enabled       &widget
ui_widget_selected      &widget
ui_widget_pressed       &widget
# scroll bars, the hall of fame, further records
scroll_get              &scroller
scroll_set              &scroller -5..200 -5..100 -5..200
scroll_size             &scrollbar
scroll_from_pixel       &scrollbar
scroll_to_pixel         &scrollbar
scroll_up               &scroller
scroll_down             &scroller
fame_pack               &entries
fame_unpack             &entries
fame_insert             &entries 0..200
compare_orders          &order &order
effect_cancel           0..4095
effect_update
explosion_start         0..19 onmap 0..1000 ref
deviation_area          0..19 onmap 0..64
map_spice_add           &landtile
"""

# Functions that draw, on real states with a screen (function_diff_screen.py).
TABLE_SCREEN = """
character_width         0..255
string_width            s:Harvester|The_building_is_damaged.|0123456789|
window_select           0..10
window_clear
page_select             0..5
page_clear              0..5
page_copy_rect          0..10 0..100 0..10 0..100 1..20 1..60 0..3 0..3
palette_set             &palette
palette_set_color       &palette 0..255 &palette
sprite_width            &sprite
sprite_height           &sprite
sprite_height_set       &sprite 1..40
image_for_house         0..353 0..5
bevel_draw              0..200 0..100 8..100 8..60 0..3 0|1
border_draw             0..200 0..100 100..319 100..199 0..255
draw_meter              0 -1..300 0..300
credit_draw             0..5 -1..1
panel_draw              0|1
panel_state             0|1
map_render              0|1 0|1 0|1
map_render_update       0..3
minimap_draw            0..3
minimap_tile_draw       0..4095
ui_widget_draw          &item
ui_widget_draw_stippled &item 0..255
ui_list_draw            &widget
stipple                 0..200 0..100 1..100 1..60 0..255
selection_cycle         0|1
palette_animate
screen_redraw           0|2
purchase_digits         s:12345|0|999 0..200 0..150 0..15 0..15 4..8
fame_label              s:Name|Score|Total 0..180
fame_heading            0..3 0..3
fame_rank_text          0..300 0..30
mentat_caption          s:Harkonnen
region_cycle
ui_state_transition     0..5 @placement_type=0..18
edit_cursor_draw        0..300 0..180
menu_text               0..3
remap_house_fill        0..5
window_draw             0..10 0|1 0|1
panel_button_text_set
unit_describe           &unit
unit_select             &unit
victory_empty
picture_interleave      2 3 0..1
picture_deinterleave    2 3 0..1
ui_build_draw           &item
ui_selection_icon_draw  &item
ui_text_button_draw     &item
menu_palette_restore
menu_palette_dim
graphics_shuffled_copy  0..20 0..100 0..20 0..100 1..10 1..30 0|2 0|2
ui_selection_center     &item
ui_cancel_button        &item
ui_build_button         &item
ui_repair_button        &item
ui_list_dispatch        &widget 0..400
ui_list_poll            &widget
ui_list_poll_key        &widget
ui_map_key              0..400
language_file_name      s:MESSAGE|DUNE
palace_activate         &structure
region_hit
reset_game
vm_destroyed            &script:unit
icon_release
resource_slot_clear     0..5
page_or_slot_clear      0..5
sprite_height_apply_copy &sprite
menu_save_under         &item
menu_scroll             0..3 0..3
fame_close              &item
purchase_order          0..3
purchase_highlight      0|1
hint_show               0..10 0..3
help_next               s:ABCDEF
mentat_split            s:Harvester_is_here. 0..3
mentat_refresh
initialize_icons_discard
ui_map_input            &item
"""

# function_diff_flow.py: functions that wait for input or the clock
TABLE_FLOW = """
clock_wait              0..20
fame_wait               0..40
fame_blink
menu_file_list          0|1
menu_edit_name          0..4
menu_read_options
menu_first_free
menu_refresh            0|1
menu_save_name          s:Attack|the-end|A|Hi_there_you| 0..4
menu_run                &widget
menu_options_dialog     &widget
help_move               -3..3
mentat_close
mentat_animate          0..3
mentat_detail           0..10
mentat_update
region_map_show         0..2 0..9
sequence_free
sequence_tick           0..2
credits_release
meanwhile_show
page_rect_dissolve      0..10 0..50 0..10 0..50 8..80 8..80 0|2 0|2
palette_fade            &palette 0..60
palette_fade_between    &palette &palette 0..60
window_prompt_wait      s:Attack|the-end|A|Hi_there_you| 0..4 0..100 0..300
window_prompt_set       s:Attack|the-end|A|Hi_there_you| 0..4 0..100 0..300
window_number_print     i
window_print            s:Attack|the-end|A|Hi_there_you|
window_scroll
window_flush
window_next_character
mission_start           0..2 1..22
save_game               s:Attack|the-end|A|Hi_there_you| s:Attack|the-end|A|Hi_there_you|
campaign_save_scenario  0..2 1..22
dialog_show             s:Attack|the-end|A|Hi_there_you| 0..2
dialog_wrap             s:Attack|the-end|A|Hi_there_you| 100..300 0..8
text_format_draw        s:Attack|the-end|A|Hi_there_you| 0..300 0..190 0..255 0..255 0..0x1ff
fame_buttons            &scratch
purchase_run            window.panel window.starport window.upgrade ^closed
purchase_setup          ^closed
purchase_build          ^closed ^bare
purchase_list           ^closed
purchase_load_gray      ^window ^dirty
purchase_detail         ^window
purchase_text           s:Attack|the-end|A|Hi_there_you| ^window
purchase_quantity       ^window
purchase_highlight      0|1 ^window
purchase_restore        ^window
purchase_invoice        ^window
purchase_scroll_by      -5..5 ^window
purchase_bounce         -1|1 ^window
purchase_next           &button:purchase_next ^window
purchase_previous       &button:purchase_previous ^window
purchase_confirm        &button:purchase_confirm ^window
purchase_select         &button:purchase_select ^window
purchase_add            &button:purchase_add ^window
purchase_remove         &button:purchase_remove ^window
purchase_cancel         &button:purchase_cancel ^window
purchase_cancel         0 ^window
purchase_upgrade        &button:purchase_upgrade ^window
purchase_show           &button:purchase_show ^window
widget_create           0..200 0..150 8..100 8..40 0..1 0..1 0..1
text_resource_load      s:Attack|the-end|A|Hi_there_you|
config_write            s:Attack|the-end|A|Hi_there_you| &scratch
menu_confirm_dialog     101|118|119|326   # the questions the program asks
menu_fill               &widget 0|1
brief_mission
brief_win
intro_logos
mission_start_brief     0..2 1..22
help_run                &widget
brief_lose
house_choose
fame_open               0..2
"""

# Tried and not equal; function_diff_flow.py --open runs them. None was
# shown to be a fault of the port, and none is shown not to be. Most get a world
# they cannot use: no dialog, animation, font or file, or a random widget. The
# cause was not found for region_load, intro and help_text.
TABLE_FLOW_OPEN = """
menu_button_draw        &widget
menu_build              &widget
menu_restore_under      &widget
help_open               0..2
help_poll
help_read
help_build
help_index              0..3
help_draw               0..3
help_choose             &widget
help_scroll             &widget
mentat_open             s:Attack|the-end|A|Hi_there_you| 0..2
mentat_manual_questions
mentat_key              &widget
region_choose           0..9 ^region_load
region_history          0..9 ^region_load
region_assign           0..9 0..2 ^region_load
region_changes          0..9 ^region_load
region_piece            0..2 0..27 0|1 ^region_load
region_reset
region_load
region_blink            0..27 &scratch ^region_load
sequence_run
sequence_frame_advance  0..1
intro
credits_play
credits_load
finale_show
scenario_save           0..2 1..22
vm_message              &script:unit
vm_dialog               &script:unit
team_message            &script:unit
unit_action_button      &widget
ui_selection_icon_button &widget
fame_results            0..1000 0..2 0..100 0..100 0..100 0..100 0..100 1..9
fame_clear              &widget
edit_run                &scratch 1..12 0..4 &scratch &scratch 0|1
scroll_press            &widget
scroll_draw             &widget
help_text               s:Attack|the-end|A|Hi_there_you| 0..10 &scratch 0..100
whole_file_size         s:Attack|the-end|A|Hi_there_you|
whole_file_load         s:Attack|the-end|A|Hi_there_you| &scratch
config_read             s:Attack|the-end|A|Hi_there_you| &scratch
"""
