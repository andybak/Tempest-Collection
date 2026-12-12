#pragma once
#include "object_lists.h"

namespace tempest2000 {
class ObjectCallbacks {
public:
    virtual ~ObjectCallbacks() = default;
    virtual ConditionCodes update(GameMemory&, GameAddress object, uint16_t type,
                                  ConditionCodes incoming) = 0;
    virtual ConditionCodes draw(GameMemory&, GameAddress object, uint16_t type,
                                ConditionCodes incoming) = 0;
    virtual ConditionCodes draw_pixel(GameMemory&, GameAddress object,
                                      ConditionCodes incoming) = 0;
    virtual void wait_for_gpu() = 0;
};

ConditionCodes update_object_list(GameMemory&, ObjectCallbacks&, ConditionCodes);
ConditionCodes draw_object_list(GameMemory&, GameAddress first, ObjectCallbacks&,
                                ConditionCodes);
ConditionCodes reclaim_simple_object(GameMemory&, GameAddress object, ConditionCodes);
}
