#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

using ObjRef = uint32_t;
constexpr ObjRef NULL_OBJ_REF = std::numeric_limits<uint32_t>::max();

enum class ObjTag { String, List };

struct GarbageCollectionContext {
  std::vector<std::byte> from_space;
  std::vector<std::byte> to_space;

  size_t capacity;
  ObjRef end_ptr;
};

struct GcHeader {
  ObjTag tag;
  ObjRef forward_ptr = NULL_OBJ_REF;
};

struct StringObj : GcHeader {
  uint32_t length;

  char *chars() { return reinterpret_cast<char *>(this + 1); }
  const char *chars() const { return reinterpret_cast<const char *>(this + 1); }
};

struct ListObj : GcHeader {
  uint32_t length;
  uint32_t capacity;

  ObjRef *items() { return reinterpret_cast<ObjRef *>(this + 1); }
  const ObjRef *items() const { return reinterpret_cast<const ObjRef *>(this + 1); }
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
void collet_garbage(GarbageCollectionContext &gc);
void copy_object(GarbageCollectionContext &gc, ObjRef obj_ref, size_t size);
