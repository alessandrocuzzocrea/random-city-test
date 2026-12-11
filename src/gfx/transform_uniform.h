#pragma once

struct TransformUniform {
    float time;
    float aspect;
};

static_assert(sizeof(TransformUniform) == 8);
