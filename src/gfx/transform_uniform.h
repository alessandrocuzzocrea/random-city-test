#pragma once

struct TransformUniform {
    float time;
    float aspect;
    float padding[2];
};

static_assert(sizeof(TransformUniform) == 16);
