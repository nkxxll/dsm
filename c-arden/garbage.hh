#pragma once
#include "value.hh"

#include <cstddef>
#include <string_view>
#include <vector>

struct GarbageCollectionContext {
  std::vector<std::byte> from_space;
  std::vector<std::byte> to_space;

  size_t capacity;
  size_t to_capacity;
  ObjRef end_ptr;
  ObjRef to_end_ptr;
};

void *obj_ptr(GarbageCollectionContext &gc, ObjRef ref);
template <typename T> T *as_obj(GarbageCollectionContext &gc, ObjRef ref) {
  return static_cast<T *>(obj_ptr(gc, ref));
}

GarbageCollectionContext make_garbage_collector();
ObjRef allocate_obj(GarbageCollectionContext &gc, size_t size);
ObjRef allocate_string(GarbageCollectionContext &gc, std::string_view value);
ObjRef allocate_list(GarbageCollectionContext &gc, uint32_t capacity);
size_t object_size(const GcHeader *obj);
void collet_garbage(GarbageCollectionContext &gc, std::vector<VmValue> stack,
                    std::vector<VmValue> globals);
ObjRef copy_object(GarbageCollectionContext &gc, ObjRef ref, GcHeader &ghc,
                   size_t size);
