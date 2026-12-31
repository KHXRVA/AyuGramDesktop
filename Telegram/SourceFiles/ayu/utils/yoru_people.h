// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/data/entities.h"

namespace YoruPeople {

void Start();
void Finish();

[[nodiscard]] bool IsDeveloper(ID id);
[[nodiscard]] bool IsSupporter(ID id);

} // namespace YoruPeople
