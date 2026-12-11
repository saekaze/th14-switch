#include <cstdint>
#include <unordered_map>
#include <vector>

namespace th14n {
namespace {
// Distinct pointers ever stored: call sites of the loaded scripts and a few
// long-lived owners, so the table stays small. Never shrinks, so a handle
// read back late still resolves to the same address it was made from.
std::vector<const void*>& table() { static std::vector<const void*> t{nullptr}; return t; }
std::unordered_map<const void*, std::uint32_t>& index() { static std::unordered_map<const void*, std::uint32_t> m; return m; }
}
std::uint32_t ptr32(const void* pointer) {
    if (!pointer) return 0;
    auto& m = index();
    auto it = m.find(pointer);
    if (it != m.end()) return it->second;
    auto& t = table();
    const auto handle = std::uint32_t(t.size());
    t.push_back(pointer);
    m.emplace(pointer, handle);
    return handle;
}
void* unptr32(std::uint32_t handle) {
    auto& t = table();
    return handle < t.size() ? const_cast<void*>(t[handle]) : nullptr;
}
}
