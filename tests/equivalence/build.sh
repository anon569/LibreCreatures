#!/bin/sh
# Builds the equivalence tests as 32-bit Windows programs (MinGW), to run
# under Wine beside an original Creatures.exe.  Two of each: LC as shipped
# (fixes on) and LC built native (LC_NATIVE_MODE).  The test is linked at
# the original's base with image_hole.ld, which leaves room for the
# original's sections (see native_image.hpp).
#
#   tests/equivalence/build.sh [out-dir]
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/c1
out=${1:-$here/build}
mkdir -p "$out"
cxx=i686-w64-mingw32-g++
flags="-std=c++17 -O2 -Wall -I$src -static -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase \
    -Wl,-T,$here/image_hole.ld"
lc="$src/biochemistry/biochemistry.cpp $src/common/compat.cpp \
    $src/common/static_data.cpp $src/common/logging.cpp $src/creatures/genome.cpp"
# fixed: LC as shipped; native: every fix off; row50/row51: native except
# that one row, to attribute the fixed build's differences.
for mode in fixed native row50 row51; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row*) define="-DLC_NATIVE_MODE -DLC_FIX_${mode#row}=1 -DEQUIVALENCE_EXPECT=1" ;;
    esac
    $cxx $flags $define -o "$out/biochemistry_equivalence_$mode.exe" \
        "$here/biochemistry_equivalence.cpp" "$here/native_image.cpp" \
        "$here/recorder_stubs.cpp" $lc
done
# The brain: native, as shipped, and native with one brain row fixed each.
brain="$src/brain/brain.cpp $src/brain/lobe.cpp $src/brain/neuron.cpp \
       $src/brain/rules.cpp $src/brain/brain_recorder.cpp $src/common/lab_trace.cpp \
       $src/common/compat.cpp $src/common/static_data.cpp $src/common/logging.cpp \
       $src/creatures/genome.cpp"
# rowN: native with row N fixed, to attribute the fixed build's differences.
for mode in fixed native row2 row4 row5 row6; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row*) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1"
              for row in $(echo "${mode#row}" | tr _ ' '); do
                  define="$define -DLC_FIX_$row=1"
              done ;;
    esac
    $cxx $flags $define -Wl,--wrap=rand -Wl,--wrap=srand \
        -o "$out/brain_equivalence_$mode.exe" \
        "$here/brain_equivalence.cpp" "$here/native_image.cpp" $brain
done
# The stimulus sink: creature.cpp and what it reaches.  Symbols it reaches
# but the function under test never calls are trap stubs (trap_stubs.py).
creature="$src/creatures/creature.cpp $src/creatures/attention.cpp $src/objects/object.cpp \
          $src/creatures/skeleton.cpp $src/creatures/joint_tables.cpp $src/creatures/part_pictures.cpp \
          $src/creatures/registry.cpp $src/creatures/learned_words.cpp \
          $src/world/geometry.cpp $src/creatures/bacterium.cpp $src/brain/instinct.cpp \
          $src/creatures/voice.cpp $src/common/time.cpp $brain $src/biochemistry/biochemistry.cpp"
for mode in fixed native row9; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row*) define="-DLC_NATIVE_MODE -DLC_FIX_${mode#row}=1 -DEQUIVALENCE_EXPECT=1" ;;
    esac
    exe="$out/stimulus_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/stimulus_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/stimulus_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/stimulus_$mode.link" "$out/stimulus_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/stimulus_equivalence.cpp" "$here/native_image.cpp" \
        "$out/stimulus_traps_$mode.cpp" $creature
done
# Action selection: the same closure, rand shared as for the brain.
for mode in fixed native row11; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row*) define="-DLC_NATIVE_MODE -DLC_FIX_${mode#row}=1 -DEQUIVALENCE_EXPECT=1" ;;
    esac
    exe="$out/action_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/action_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/action_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/action_$mode.link" "$out/action_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/action_equivalence.cpp" "$here/native_image.cpp" \
        "$out/action_traps_$mode.cpp" $creature
done
# The drive state: the creature closure; nothing it reaches is called.
for mode in fixed native row88; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row*) define="-DLC_NATIVE_MODE -DLC_FIX_${mode#row}=1 -DEQUIVALENCE_EXPECT=1" ;;
    esac
    exe="$out/drive_state_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/drive_state_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/drive_state_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/drive_state_$mode.link" "$out/drive_state_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/drive_state_equivalence.cpp" "$here/native_image.cpp" \
        "$out/drive_state_traps_$mode.cpp" $creature
done
# Dreaming: the creature closure, with the brain and biochemistry builders.
# rows: native with only the brain and biochemistry rows fixed, the only
# switches the dreaming code reaches.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_2=1 -DLC_FIX_4=1 \
                      -DLC_FIX_5=1 -DLC_FIX_6=1 -DLC_FIX_50=1 -DLC_FIX_51=1" ;;
    esac
    exe="$out/dream_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/dream_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/dream_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/dream_$mode.link" "$out/dream_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/dream_equivalence.cpp" "$here/native_image.cpp" \
        "$out/dream_traps_$mode.cpp" $creature
done
# Attention: the creature closure, rand shared.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_8=1 -DLC_FIX_40=1" ;;
    esac
    exe="$out/attention_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/attention_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/attention_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/attention_$mode.link" "$out/attention_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/attention_equivalence.cpp" "$here/native_image.cpp" \
        "$out/attention_traps_$mode.cpp" $creature
done
# Perception: the creature closure, rand shared.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_9=1 -DLC_FIX_38=1 -DLC_FIX_73=1" ;;
    esac
    exe="$out/perception_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/perception_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/perception_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/perception_$mode.link" "$out/perception_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/perception_equivalence.cpp" "$here/native_image.cpp" \
        "$out/perception_traps_$mode.cpp" $creature
done
# Goal direction: the creature closure, rand shared.  The code under test has
# no switch, so there is no row build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/goal_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/goal_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/goal_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/goal_$mode.link" "$out/goal_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/goal_equivalence.cpp" "$here/native_image.cpp" \
        "$out/goal_traps_$mode.cpp" $creature
done
# Map geometry: the room functions and Object::UpdateMovementBounds.
geometry="$src/world/map.cpp $src/platform/mfc_adapters.cpp $src/objects/object.cpp \
          $src/world/geometry.cpp $src/common/compat.cpp"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_22=1" ;;
    esac
    exe="$out/geometry_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/geometry_equivalence.cpp" \
        "$here/native_image.cpp" $geometry > "$out/geometry_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/geometry_$mode.link" "$out/geometry_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/geometry_equivalence.cpp" "$here/native_image.cpp" \
        "$out/geometry_traps_$mode.cpp" $geometry
done
# Creature fan-out: the creature closure with the event producers and the map.
fanout="$src/creatures/events.cpp $src/world/map.cpp $creature"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_17=1 -DLC_FIX_22=1 -DLC_FIX_73=1" ;;
    esac
    exe="$out/fanout_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/fanout_equivalence.cpp" \
        "$here/native_image.cpp" $fanout > "$out/fanout_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/fanout_$mode.link" "$out/fanout_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/fanout_equivalence.cpp" "$here/native_image.cpp" \
        "$out/fanout_traps_$mode.cpp" $fanout
done
# Skeleton: the creature closure with the body, the entity, the image and
# the map.
skeleton="$src/creatures/body.cpp $src/objects/entity.cpp $src/display/image.cpp \
          $src/world/map.cpp $creature"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_22=1 -DLC_FIX_88=1 -DLC_FIX_93=1 -DLC_FIX_109=1 -DLC_FIX_117=1 -DLC_FIX_118=1 -DLC_FIX_121=1 -DLC_FIX_131=1 -DLC_FIX_132=1 -DLC_FIX_133=1" ;;
    esac
    exe="$out/skeleton_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/skeleton_equivalence.cpp" \
        "$here/native_image.cpp" $skeleton > "$out/skeleton_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/skeleton_$mode.link" "$out/skeleton_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/skeleton_equivalence.cpp" "$here/native_image.cpp" \
        "$out/skeleton_traps_$mode.cpp" $skeleton
done
# The body sprite files made again at a world's load: the skeleton closure.
for mode in fixed native; do
    [ "$mode" = native ] && define=-DLC_NATIVE_MODE || define=
    exe="$out/body_sprites_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/body_sprites_equivalence.cpp" \
        "$here/native_image.cpp" $skeleton > "$out/body_sprites_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/body_sprites_$mode.link" "$out/body_sprites_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/body_sprites_equivalence.cpp" "$here/native_image.cpp" \
        "$out/body_sprites_traps_$mode.cpp" $skeleton
done
# Vehicles, lifts and call buttons: the skeleton closure with the objects.
vehicle="$src/objects/vehicle.cpp $src/objects/lift.cpp $src/objects/call_button.cpp \
         $src/objects/simple_object.cpp $src/objects/compound_object.cpp $skeleton"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_23=1 -DLC_FIX_41=1 -DLC_FIX_45=1 -DLC_FIX_52=1" ;;
    esac
    exe="$out/vehicle_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/vehicle_equivalence.cpp" \
        "$here/native_image.cpp" $vehicle > "$out/vehicle_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/vehicle_$mode.link" "$out/vehicle_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/vehicle_equivalence.cpp" "$here/native_image.cpp" \
        "$out/vehicle_traps_$mode.cpp" $vehicle
done
# Simple objects: the vehicle closure with the creature fan-out.
simple="$src/creatures/events.cpp $vehicle"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_22=1 -DLC_FIX_27=1" ;;
    esac
    exe="$out/simple_object_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/simple_object_equivalence.cpp" \
        "$here/native_image.cpp" $simple > "$out/simple_object_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/simple_object_$mode.link" "$out/simple_object_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/simple_object_equivalence.cpp" "$here/native_image.cpp" \
        "$out/simple_object_traps_$mode.cpp" $simple
done
# Learned words and phrases: the creature closure, rand shared.
for mode in fixed native rows row129; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_14=1 -DLC_FIX_129=1" ;;
        row129) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_129=1" ;;
    esac
    exe="$out/words_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/words_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/words_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/words_$mode.link" "$out/words_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/words_equivalence.cpp" "$here/native_image.cpp" \
        "$out/words_traps_$mode.cpp" $creature
done
# Heard words: the creature closure, rand shared.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_9=1 -DLC_FIX_37=1 -DLC_FIX_39=1 \
                      -DLC_FIX_129=1" ;;
    esac
    exe="$out/heard_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/heard_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/heard_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/heard_$mode.link" "$out/heard_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/heard_equivalence.cpp" "$here/native_image.cpp" \
        "$out/heard_traps_$mode.cpp" $creature
done
# Environment loci and life stage: the creature closure.  The code under test
# has no switch, so there is no row build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/life_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/life_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/life_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/life_$mode.link" "$out/life_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/life_equivalence.cpp" "$here/native_image.cpp" \
        "$out/life_traps_$mode.cpp" $creature
done
# Death: the creature closure; what Die calls is recorders on both sides.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/die_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/die_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/die_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/die_$mode.link" "$out/die_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/die_equivalence.cpp" "$here/native_image.cpp" \
        "$out/die_traps_$mode.cpp" $creature
done
# Creature gene expression: the creature closure.  The code under test has
# no switch, so there is no row build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/express_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/express_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/express_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/express_$mode.link" "$out/express_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/express_equivalence.cpp" "$here/native_image.cpp" \
        "$out/express_traps_$mode.cpp" $creature
done
# Biochemistry genes: the biochemistry closure.  No switch, no row build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    $cxx $flags $define -o "$out/biogenes_equivalence_$mode.exe" \
        "$here/biogenes_equivalence.cpp" "$here/native_image.cpp" \
        "$here/recorder_stubs.cpp" $lc
done
# Brain genes: the brain closure, with rand shared.  No switch, no row
# build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    $cxx $flags $define -Wl,--wrap=rand -Wl,--wrap=srand \
        -o "$out/braingenes_equivalence_$mode.exe" \
        "$here/braingenes_equivalence.cpp" "$here/native_image.cpp" $brain
done
# Skeleton genes: the skeleton closure with the gallery, palette, sprite
# file and resource host code.  SSE maths, as the MSVC build of the game,
# for the palette remap's float steps.
skelgenes="$src/display/gallery.cpp $src/display/palette.cpp $src/display/sprite_cache.cpp \
           $src/application/resource_hosts.cpp $skeleton"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_83=1 -DLC_FIX_88=1 -DLC_FIX_116=1 -DLC_FIX_117=1 -DLC_FIX_118=1 -DLC_FIX_120=1 -DLC_FIX_122=1 -DLC_FIX_123=1 -DLC_FIX_124=1 -DLC_FIX_125=1 -DLC_FIX_126=1 -DLC_FIX_127=1 -DLC_FIX_128=1" ;;
    esac
    exe="$out/skelgenes_equivalence_$mode.exe"
    $cxx $flags -msse2 -mfpmath=sse $define -Wl,--wrap=rand -Wl,--wrap=srand -Wl,--no-demangle \
        -o "$exe" "$here/skelgenes_equivalence.cpp" "$here/native_image.cpp" $skelgenes \
        > "$out/skelgenes_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/skelgenes_$mode.link" "$out/skelgenes_traps_$mode.cpp"
    $cxx $flags -msse2 -mfpmath=sse $define -Wl,--wrap=rand -Wl,--wrap=srand -o "$exe" \
        "$here/skelgenes_equivalence.cpp" "$here/native_image.cpp" "$out/skelgenes_traps_$mode.cpp" \
        $skelgenes
done
# Breeding: the genome recombination.  Row 7 is the switch in the code
# under test; the rows build is native with that row fixed.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_7=1" ;;
    esac
    $cxx $flags $define -o "$out/breed_equivalence_$mode.exe" "$here/breed_equivalence.cpp" \
        "$here/native_image.cpp" $src/creatures/genome.cpp $src/common/compat.cpp \
        $src/common/static_data.cpp $src/common/logging.cpp
done
# The Object base (constructor, continuous sound, destructor) and
# SimpleObject's click selectors.
object="$src/sound/sound.cpp $vehicle"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/object_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/object_equivalence.cpp" \
        "$here/native_image.cpp" $object > "$out/object_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/object_$mode.link" "$out/object_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/object_equivalence.cpp" "$here/native_image.cpp" \
        "$out/object_traps_$mode.cpp" $object
done
# The blackboard: its words, values and display, drawn through each side's
# own image code.  Row 96 is the switch in the code under test; the rows
# build is native with that row fixed.
board="$src/brain/blackboard.cpp $vehicle"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_96=1" ;;
    esac
    exe="$out/blackboard_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/blackboard_equivalence.cpp" \
        "$here/native_image.cpp" $board > "$out/blackboard_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/blackboard_$mode.link" "$out/blackboard_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/blackboard_equivalence.cpp" "$here/native_image.cpp" \
        "$out/blackboard_traps_$mode.cpp" $board
done
# The pointer tool's bubbles and text.
tool="$src/ui/tools.cpp $vehicle"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/pointer_tool_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/pointer_tool_equivalence.cpp" \
        "$here/native_image.cpp" $tool > "$out/pointer_tool_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/pointer_tool_$mode.link" "$out/pointer_tool_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/pointer_tool_equivalence.cpp" "$here/native_image.cpp" \
        "$out/pointer_tool_traps_$mode.cpp" $tool
done
# What shows the selected creature: application.cpp and the three displays'
# functions, rand counted.  No row in the code under test.
selection="$src/application/application.cpp $src/ui/main_window.cpp $src/ui/eye_view.cpp \
           $src/ui/views.cpp $creature"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/selection_equivalence_$mode.exe"
    wrap="-Wl,--wrap=rand -Wl,--wrap=srand"
    $cxx $flags $define $wrap -Wl,--no-demangle -o "$exe" "$here/selection_equivalence.cpp" \
        "$here/native_image.cpp" $selection > "$out/selection_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/selection_$mode.link" "$out/selection_traps_$mode.cpp"
    $cxx $flags $define $wrap -o "$exe" "$here/selection_equivalence.cpp" "$here/native_image.cpp" \
        "$out/selection_traps_$mode.cpp" $selection
done
# A creature's genome loci: the creature closure.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/locus_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/locus_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/locus_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/locus_$mode.link" "$out/locus_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/locus_equivalence.cpp" "$here/native_image.cpp" \
        "$out/locus_traps_$mode.cpp" $creature
done
# A creature's voice: the creature closure; the original's CString work
# runs in the install's MFC at run time.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/voice_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/voice_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/voice_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/voice_$mode.link" "$out/voice_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/voice_equivalence.cpp" "$here/native_image.cpp" \
        "$out/voice_traps_$mode.cpp" $creature
done
# The infection attempt of the world's bacterium phase: tick.cpp with the
# creature closure, rand shared by formula.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/infection_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/infection_equivalence.cpp" \
        "$here/native_image.cpp" "$src/world/tick.cpp" $creature > "$out/infection_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/infection_$mode.link" "$out/infection_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/infection_equivalence.cpp" "$here/native_image.cpp" \
        "$out/infection_traps_$mode.cpp" "$src/world/tick.cpp" $creature
done
# One idle cycle of the main loop: application.cpp; what the rest of it can
# reach is trap stubs.  row114: native with that row fixed, to show that LC
# as shipped sleeps because of that row alone.
idle="$src/application/application.cpp $src/common/compat.cpp"
for mode in fixed native row114; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        row114) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_114=1" ;;
    esac
    exe="$out/idle_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/idle_equivalence.cpp" \
        "$here/native_image.cpp" $idle > "$out/idle_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/idle_$mode.link" "$out/idle_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/idle_equivalence.cpp" "$here/native_image.cpp" \
        "$out/idle_traps_$mode.cpp" $idle
done
# A creature's bacterium: the creature closure.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/bacterium_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/bacterium_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/bacterium_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/bacterium_$mode.link" "$out/bacterium_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/bacterium_equivalence.cpp" "$here/native_image.cpp" \
        "$out/bacterium_traps_$mode.cpp" $creature
done
# A creature's status for kits: the creature closure; the original's
# CString work runs in the install's MFC at run time.  Rows 15 and 43 are
# the switches in the code under test.
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_15=1 -DLC_FIX_43=1" ;;
    esac
    exe="$out/status_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/status_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/status_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/status_$mode.link" "$out/status_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/status_equivalence.cpp" "$here/native_image.cpp" \
        "$out/status_traps_$mode.cpp" $creature
done
# A creature's runtime reset, field by field through the load test's table:
# the creature closure; the original's CStrings in the install's MFC.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/initialize_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/initialize_equivalence.cpp" \
        "$here/native_image.cpp" $creature > "$out/initialize_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/initialize_$mode.link" "$out/initialize_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/initialize_equivalence.cpp" "$here/native_image.cpp" \
        "$out/initialize_traps_$mode.cpp" $creature
done
# The object variables: the CAOS interpreter's r-value reader.  Its
# closure is large and mostly never called, so it is trap stubs.
rvalue="$src/scripting/macro.cpp $src/scripting/macro_holder.cpp $src/scripting/tables.cpp \
        $src/scripting/classifier_scripts.cpp $src/objects/object.cpp $src/common/compat.cpp \
        $src/common/lab_trace.cpp $src/common/static_data.cpp $src/common/logging.cpp"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/rvalue_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/rvalue_equivalence.cpp" \
        "$here/native_image.cpp" $rvalue > "$out/rvalue_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/rvalue_$mode.link" "$out/rvalue_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/rvalue_equivalence.cpp" "$here/native_image.cpp" \
        "$out/rvalue_traps_$mode.cpp" $rvalue
done
# The world view's middle-button drag (views.cpp) and the camera commands of
# CAOS (macro.cpp); what they can reach but never call is trap stubs.
view="$src/ui/views.cpp $src/scripting/macro.cpp $src/scripting/macro_holder.cpp \
      $src/scripting/tables.cpp $src/scripting/classifier_scripts.cpp $src/objects/object.cpp \
      $src/common/compat.cpp $src/common/lab_trace.cpp $src/common/static_data.cpp \
      $src/common/logging.cpp"
for mode in fixed native rows; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
        rows) define="-DLC_NATIVE_MODE -DEQUIVALENCE_EXPECT=1 -DLC_FIX_94=1" ;;
    esac
    exe="$out/view_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/view_equivalence.cpp" \
        "$here/native_image.cpp" $view > "$out/view_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/view_$mode.link" "$out/view_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/view_equivalence.cpp" "$here/native_image.cpp" \
        "$out/view_traps_$mode.cpp" $view
done
# The world view's scroll bars and world sizes: views.cpp, as above.  No
# row switches these functions, so there is no rows build.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/scroll_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/scroll_equivalence.cpp" \
        "$here/native_image.cpp" $view > "$out/scroll_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/scroll_$mode.link" "$out/scroll_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/scroll_equivalence.cpp" "$here/native_image.cpp" \
        "$out/scroll_traps_$mode.cpp" $view
done
# The Camera menu's favourite places: document.cpp and places.cpp.  No row
# switches these functions, so there is no rows build.
places="$src/application/document.cpp $src/world/places.cpp $src/common/compat.cpp \
        $src/common/lab_trace.cpp $src/common/static_data.cpp $src/common/logging.cpp"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    $cxx $flags $define -o "$out/places_equivalence_$mode.exe" "$here/places_equivalence.cpp" \
        "$here/native_image.cpp" $places
done
# The status bar's life force, score and clock panes: event_bar.cpp; the
# original's CString work runs in the install's MFC at run time.  The code
# under test has no switch, so there is no row build.
status_bar="$src/ui/event_bar.cpp $src/common/compat.cpp $src/common/lab_trace.cpp \
            $src/common/static_data.cpp $src/common/logging.cpp"
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/status_bar_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/status_bar_equivalence.cpp" \
        "$here/native_image.cpp" $status_bar > "$out/status_bar_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/status_bar_$mode.link" "$out/status_bar_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/status_bar_equivalence.cpp" "$here/native_image.cpp" \
        "$out/status_bar_traps_$mode.cpp" $status_bar
done
# A saved instinct: instinct.cpp; the brain and biochemistry code that the
# dream step reaches (not under test) is trap stubs.
for mode in fixed native; do
    case $mode in
        fixed) define= ;;
        native) define=-DLC_NATIVE_MODE ;;
    esac
    exe="$out/instinct_equivalence_$mode.exe"
    $cxx $flags $define -Wl,--no-demangle -o "$exe" "$here/instinct_equivalence.cpp" \
        "$here/native_image.cpp" "$src/brain/instinct.cpp" > "$out/instinct_$mode.link" 2>&1 || true
    python3 "$here/trap_stubs.py" "$out/instinct_$mode.link" "$out/instinct_traps_$mode.cpp"
    $cxx $flags $define -o "$exe" "$here/instinct_equivalence.cpp" "$here/native_image.cpp" \
        "$out/instinct_traps_$mode.cpp" "$src/brain/instinct.cpp"
done
# The world test's native side: the original's own load and save, through
# the real MFC; no LC code (LC's side is the game, see run_world.sh).
$cxx $flags -o "$out/world_roundtrip_native.exe" "$here/world_roundtrip_native.cpp" \
    "$here/native_image.cpp"
echo "built in $out"

