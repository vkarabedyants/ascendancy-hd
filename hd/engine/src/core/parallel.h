// A small pool of worker threads for the HD layer's pixel work.
#pragma once

#include <functional>

namespace oa {

// Calls `fn(0) .. fn(n - 1)`, shared between the calling thread and the
// pool's workers, and returns when all are done. Calls from inside `fn` run
// on the calling thread. `fn` must not throw.
void parallel_for(int n, const std::function<void(int)>& fn);

}  // namespace oa
