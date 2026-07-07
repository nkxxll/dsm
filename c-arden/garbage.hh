#pragma once
#include "value.hh"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct GarbageCollectionContext {
  std::vector<std::byte> from_space;
  std::vector<std::byte> to_space;

  size_t capacity;
  size_t to_capacity;
  ObjRef end_ptr;
  ObjRef to_end_ptr;

  std::vector<VmValue> *stack_roots;
  std::unordered_map<std::string, VmValue> *global_roots;
};

void *obj_ptr(GarbageCollectionContext &gc, ObjRef ref);
template <typename T> T *as_obj(GarbageCollectionContext &gc, ObjRef ref) {
  return static_cast<T *>(obj_ptr(gc, ref));
}

GarbageCollectionContext make_garbage_collector();
GarbageCollectionContext make_garbage_collector(size_t initial_heap_size);
void set_garbage_collector_roots(
    GarbageCollectionContext &gc, std::vector<VmValue> &stack,
    std::unordered_map<std::string, VmValue> &globals);
std::optional<ObjRef> allocate_obj(GarbageCollectionContext &gc, size_t size);
std::optional<ObjRef> allocate_string(GarbageCollectionContext &gc,
                                      std::string_view value);
std::optional<ObjRef> allocate_list(GarbageCollectionContext &gc,
                                    uint32_t capacity);
size_t object_size(const GcHeader *obj);
void collect_garbage(GarbageCollectionContext &gc);
ObjRef copy_object(GarbageCollectionContext &gc, ObjRef ref);
