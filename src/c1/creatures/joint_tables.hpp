#pragma once

#include "body.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviation (original-bugs.md row 116): the joints of the
// shipped norns and grendels.
//
// A .att file says where each picture of a body part is joined to the next
// part.  Most of the shipped files do not fit their pictures in some view: a
// leg or an arm stands beside the body, a foot hangs from its toes, a head
// sits off the neck.  docs/creature-joints.md tells what the faults are, where
// they come from and how the right places were found.  The corrections are
// made in memory; the files on disk are not touched.

struct JointPictureSize {
    int width = 0;
    int height = 0;
};

// The sizes of a part's ten pictures, in the order of the .att file's lines.
using JointPictureSizes = std::array<JointPictureSize, kAttachmentViewCount>;

// Corrects a shipped table where it does not fit the shipped pictures.  Both
// are known by what they hold, whatever the files are called, so other breeds
// and other art keep their own tables.
void correct_shipped_joints(const JointPictureSizes& pictures,
                            BodyAttachmentTable& table);
void correct_shipped_joints(const JointPictureSizes& pictures,
                            LimbAttachmentTable& table);

// Whether this is one of the three shipped tables that belong to the pictures
// of an old norn's head (life stage 6) but are named for life stage 3.
bool is_old_head_table(const LimbAttachmentTable& table);

} // namespace creatures1::creatures
