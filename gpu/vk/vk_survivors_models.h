#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mkwvk::survivors_models {

constexpr int kPortrait = 256;   // pixels a side
constexpr int kItemSize = 256;   // pixels a side
enum Item { kHeartContainer, kShadowBlade, kBoulder, kSpinSword, kItems };

void start(const std::string& romfs);
void show(bool on, int character, int w, int h);
bool failed(int character);
bool take(std::vector<unsigned char>& rgba, int* w, int* h, int* character, uint64_t* seq);
bool take_portrait(int character, std::vector<unsigned char>& rgba);
bool take_item(int item, std::vector<unsigned char>& rgba);

}  // namespace mkwvk::survivors_models
