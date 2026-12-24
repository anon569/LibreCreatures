#pragma once

#include "body.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviation (original-bugs.md row 116): the joints of the
// shipped norns.
//
// A .att file says where each picture of a body part is joined to the next
// part.  Some of the shipped files do not fit their pictures: a leg or an arm
// stands beside the body, a foot hangs from its toes, a head sits off the
// neck.  The corrections are kept view by view and are made in memory; the
// files on disk are not touched.

struct JointPictureSize {
    int width = 0;
    int height = 0;
};

// The sizes of a part's ten pictures, in the order of the .att file's lines.
using JointPictureSizes = std::array<JointPictureSize, kAttachmentViewCount>;

// Corrects the views of a shipped table that do not fit their pictures.  A
// view is left alone unless its joints are the shipped ones and its picture
// has the shipped size, so other breeds and other art keep their own tables.
void correct_shipped_joints(BodyPartFilenameStem stem,
                            const JointPictureSizes& pictures,
                            BodyAttachmentTable& table);
void correct_shipped_joints(BodyPartFilenameStem stem,
                            const JointPictureSizes& pictures,
                            LimbAttachmentTable& table);

// Whether this is one of the two shipped head tables that fit only the
// pictures of an old norn's head (life stage 6) but are named for life stage
// 3.  (The third, A430, fits the younger head's pictures too.)
bool is_shipped_old_head_table(BodyPartFilenameStem stem,
                               const LimbAttachmentTable& table);

} // namespace creatures1::creatures
