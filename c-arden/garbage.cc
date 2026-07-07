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

bool is_object_value(const VmValue &value) {
  return (value.tag == VmValueTag::String || value.tag == VmValueTag::List) &&
         std::holds_alternative<ObjRef>(value.data) &&
         std::get<ObjRef>(value.data) != NULL_OBJ_REF;
}

void update_ref(GarbageCollectionContext &gc, VmValue &value) {
  if (is_object_value(value)) {
    value.data = copy_object(gc, std::get<ObjRef>(value.data));
  }
}

void collect_garbage_for_allocation(GarbageCollectionContext &gc,
                                    size_t requested_size);

size_t minimum_heap_size() { return alignof(std::max_align_t); }

size_t grow_capacity(size_t capacity) {
  return align_up(capacity + std::max(capacity / 2, size_t{1}),
                  alignof(std::max_align_t));
}

size_t capacity_for_live_data(size_t live_size) {
  return align_up(std::max(live_size * 2, minimum_heap_size()),
                  alignof(std::max_align_t));
}
} // namespace

GarbageCollectionContext make_garbage_collector() {
  return make_garbage_collector(DEFAULT_HEAP_SIZE);
}

GarbageCollectionContext make_garbage_collector(size_t initial_heap_size) {
  initial_heap_size = align_up(std::max(initial_heap_size, size_t{1}),
                               alignof(std::max_align_t));
  return GarbageCollectionContext{
      .from_space = std::vector<std::byte>(initial_heap_size),
      .to_space = std::vector<std::byte>(initial_heap_size),
      .capacity = initial_heap_size,
      .to_capacity = initial_heap_size,
      .end_ptr = 0,
      .to_end_ptr = 0,
      .stack_roots = nullptr,
      .global_roots = nullptr,
  };
}

void set_garbage_collector_roots(
    GarbageCollectionContext &gc, std::vector<VmValue> &stack,
    std::unordered_map<std::string, VmValue> &globals) {
  gc.stack_roots = &stack;
  gc.global_roots = &globals;
}

void *obj_ptr(GarbageCollectionContext &gc, ObjRef ref) {
  if (ref == NULL_OBJ_REF) {
    return nullptr;
  }

  return gc.from_space.data() + ref;
}

std::optional<ObjRef> allocate_obj(GarbageCollectionContext &gc,
                                   size_t obj_size) {
  obj_size = align_up(obj_size, alignof(std::max_align_t));

  if (gc.end_ptr + obj_size > gc.capacity) {
    collect_garbage_for_allocation(gc, obj_size);
  }

  if (gc.end_ptr + obj_size > gc.capacity) {
    return std::nullopt;
  }

  ObjRef start = gc.end_ptr;
  gc.end_ptr += obj_size;
  return start;
}

std::optional<ObjRef> allocate_string(GarbageCollectionContext &gc,
                                      std::string_view value) {
  size_t size = sizeof(StringObj) + value.size() + 1;
  auto ref = allocate_obj(gc, size);
  if (!ref.has_value()) {
    return std::nullopt;
  }

  auto *string = as_obj<StringObj>(gc, *ref);
  string->tag = ObjTag::String;
  string->forward_ptr = NULL_OBJ_REF;
  string->length = static_cast<uint32_t>(value.size());
  std::memcpy(string->chars(), value.data(), value.size());
  string->chars()[value.size()] = '\0';

  return ref;
}

std::optional<ObjRef> allocate_list(GarbageCollectionContext &gc,
                                    uint32_t capacity) {
  size_t size = sizeof(ListObj) + sizeof(VmValue) * capacity;
  auto ref = allocate_obj(gc, size);
  if (!ref.has_value()) {
    return std::nullopt;
  }

  auto *list = as_obj<ListObj>(gc, *ref);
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

void collect_garbage(GarbageCollectionContext &gc) {
  collect_garbage_for_allocation(gc, 0);
}

namespace {
void collect_garbage_for_allocation(GarbageCollectionContext &gc,
                                    size_t requested_size) {
  if (gc.stack_roots == nullptr || gc.global_roots == nullptr) {
    return;
  }

  requested_size = align_up(requested_size, alignof(std::max_align_t));
  gc.to_end_ptr = 0;

  for (auto &value : *gc.stack_roots) {
    update_ref(gc, value);
  }

  for (auto &[_, value] : *gc.global_roots) {
    update_ref(gc, value);
  }

  ObjRef scan = 0;
  while (scan < gc.to_end_ptr) {
    auto *obj = reinterpret_cast<GcHeader *>(gc.to_space.data() + scan);
    size_t size = object_size(obj);

    if (obj->tag == ObjTag::List) {
      auto *list = static_cast<ListObj *>(obj);
      for (uint32_t i = 0; i < list->length; i++) {
        update_ref(gc, list->items()[i]);
      }
    }

    scan += size;
  }

  size_t target_capacity = gc.to_capacity;
  size_t required_capacity = gc.to_end_ptr + requested_size;
  while (required_capacity > target_capacity) {
    target_capacity = grow_capacity(target_capacity);
  }

  if (gc.to_end_ptr * 4 <= target_capacity) {
    target_capacity = std::max(capacity_for_live_data(gc.to_end_ptr),
                               required_capacity);
  }

  target_capacity = align_up(target_capacity, alignof(std::max_align_t));
  if (target_capacity != gc.to_capacity) {
    gc.to_space.resize(target_capacity);
    gc.to_capacity = target_capacity;
  }

  std::swap(gc.from_space, gc.to_space);
  gc.capacity = gc.to_capacity;
  gc.to_space.resize(gc.capacity);
  gc.to_capacity = gc.capacity;
  gc.end_ptr = gc.to_end_ptr;
  gc.to_end_ptr = 0;
}
} // namespace

ObjRef copy_object(GarbageCollectionContext &gc, ObjRef ref) {
  auto *gch = static_cast<GcHeader *>(obj_ptr(gc, ref));
  size_t size = object_size(gch);

  if (gch->forward_ptr != NULL_OBJ_REF) {
    return gch->forward_ptr;
  }

  while (gc.to_end_ptr + size > gc.to_capacity) {
    gc.to_capacity = std::max(grow_capacity(gc.to_capacity),
                              gc.to_end_ptr + size);
    gc.to_space.resize(gc.to_capacity);
  }

  memcpy(gc.to_space.data() + gc.to_end_ptr, gc.from_space.data() + ref, size);
  auto new_ref = gc.to_end_ptr;
  gch->forward_ptr = new_ref;
  gc.to_end_ptr += size;
  return new_ref;
}
