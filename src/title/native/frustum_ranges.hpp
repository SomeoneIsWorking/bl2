#pragma once

#include "cpu.h"

// Which triangles of a static mesh a view or a light's volume needs: the game tests the boxes of a tree of index ranges
// against the volume's planes, for every such mesh in every pass.
namespace bl2::title::native {

int frustum_test_box(X86pCpu *cpu);
int frustum_touches_box(X86pCpu *cpu);
int frustum_classify_box(X86pCpu *cpu);
int index_range_tree_collect_all(X86pCpu *cpu);
int index_range_tree_collect_in_frustum(X86pCpu *cpu);

} // namespace bl2::title::native
