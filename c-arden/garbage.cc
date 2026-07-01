#include "garbage.hh"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace {
constexpr size_t DEFAULT_HEAP_SIZE = 1024 * 1024;

size_t align_up(size_t value, size_t alignment) {
  return (value + alignment - 1) & ~(alignment - 1);
}
} // namespace

GarbageCollectionContext make_garbage_collector() {
  return GarbageCollectionContext{
      .from_space = std::vector<std::byte>(DEFAULT_HEAP_SIZE),
      .to_space = std::vector<std::byte>(DEFAULT_HEAP_SIZE),
      .capacity = DEFAULT_HEAP_SIZE,
      .end_ptr = 0};
}

void *obj_ptr(GarbageCollectionContext &gc, ObjRef ref) {
  if (ref == NULL_OBJ_REF) {
    return nullptr;
  }

  return gc.from_space.data() + ref;
}

ObjRef allocate_obj(GarbageCollectionContext &gc, size_t obj_size) {
  obj_size = align_up(obj_size, alignof(std::max_align_t));

  if (gc.end_ptr + obj_size > gc.capacity) {
    collet_garbage(gc); // currently noop
  }

  if (gc.end_ptr + obj_size > gc.capacity) {
    return NULL_OBJ_REF; // or throw / abort, depending on your VM style
  }

  ObjRef start = gc.end_ptr;
  gc.end_ptr += obj_size;
  return start;
}

ObjRef allocate_string(GarbageCollectionContext &gc, std::string_view value) {
  size_t size = sizeof(StringObj) + value.size() + 1;
  ObjRef ref = allocate_obj(gc, size);
  if (ref == NULL_OBJ_REF) {
    return NULL_OBJ_REF;
  }

  auto *string = as_obj<StringObj>(gc, ref);
  string->tag = ObjTag::String;
  string->forward_ptr = NULL_OBJ_REF;
  string->length = static_cast<uint32_t>(value.size());
  std::memcpy(string->chars(), value.data(), value.size());
  string->chars()[value.size()] = '\0';

  return ref;
}

ObjRef allocate_list(GarbageCollectionContext &gc, uint32_t capacity) {
  size_t size = sizeof(ListObj) + sizeof(ObjRef) * capacity;
  ObjRef ref = allocate_obj(gc, size);
  if (ref == NULL_OBJ_REF) {
    return NULL_OBJ_REF;
  }

  auto *list = as_obj<ListObj>(gc, ref);
  list->tag = ObjTag::List;
  list->forward_ptr = NULL_OBJ_REF;
  list->length = 0;
  list->capacity = capacity;
  std::fill_n(list->items(), capacity, NULL_OBJ_REF);

  return ref;
}

size_t object_size(const GcHeader *obj) {
  switch (obj->tag) {
  case ObjTag::String: {
    auto *string = static_cast<const StringObj *>(obj);
    return align_up(sizeof(StringObj) + string->length + 1,
                    alignof(std::max_align_t));
  }
  case ObjTag::List: {
    auto *list = static_cast<const ListObj *>(obj);
    return align_up(sizeof(ListObj) + sizeof(ObjRef) * list->capacity,
                    alignof(std::max_align_t));
  }
  }

  return 0;
}

void collet_garbage(GarbageCollectionContext &gc) {}
void copy_object(GarbageCollectionContext &gc, ObjRef obj_ref, size_t size) {}
