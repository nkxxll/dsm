#include "garbage.hh"
#include "value.hh"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <variant>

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
      .to_capacity = DEFAULT_HEAP_SIZE,
      .end_ptr = 0,
      .to_end_ptr = 0,
  };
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
  size_t size = sizeof(ListObj) + sizeof(VmValue) * capacity;
  ObjRef ref = allocate_obj(gc, size);
  if (ref == NULL_OBJ_REF) {
    return NULL_OBJ_REF;
  }

  auto *list = as_obj<ListObj>(gc, ref);
  list->tag = ObjTag::List;
  list->forward_ptr = NULL_OBJ_REF;
  list->length = 0;
  list->capacity = capacity;
  std::fill_n(list->items(), capacity, VmValue::unit());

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
    return align_up(sizeof(ListObj) + sizeof(VmValue) * list->capacity,
                    alignof(std::max_align_t));
  }
  }

  return 0;
}

void collet_garbage(GarbageCollectionContext &gc, std::vector<VmValue> &stack,
                    std::vector<VmValue> &globals) {
  for (auto &value : stack) {
    if (std::holds_alternative<ObjRef>(value.data)) {
      auto ref = std::get<ObjRef>(value.data);
      switch (value.tag) {
      case VmValueTag::List: {
        GcHeader *gch = as_obj<ListObj>(gc, ref);
        auto size = object_size(gch);
        value.data = copy_object(gc, ref, *gch, size);
        break;
      }
      case VmValueTag::String: {
        GcHeader *gch = as_obj<StringObj>(gc, ref);
        auto size = object_size(gch);
        value.data = copy_object(gc, ref, *gch, size);
        break;
      }
      case VmValueTag::Number:
      case VmValueTag::Unit:
      case VmValueTag::Bool:
        continue;
      }
    }
  }

  for (auto &value : globals) {
    if (std::holds_alternative<ObjRef>(value.data)) {
    }
  }
}

ObjRef copy_object(GarbageCollectionContext &gc, ObjRef ref, GcHeader &gch,
                   size_t size) {

  if (gch.forward_ptr != NULL_OBJ_REF) {
    return gch.forward_ptr;
  }

  if (gc.to_end_ptr + size >= gc.to_capacity) {
    gc.to_capacity *= 2;
    gc.to_space.resize(gc.to_capacity);
  }

  memcpy(gc.to_space.data() + gc.to_end_ptr, gc.from_space.data() + ref, size);
  auto new_ref = gc.to_end_ptr;
  gch.forward_ptr = new_ref;
  gc.to_end_ptr += size;
  return new_ref;
}
