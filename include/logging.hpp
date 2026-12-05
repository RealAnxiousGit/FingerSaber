#pragma once

#include "beatsaber-hook/shared/utils.hpp"
#include "paper2_scotland2/shared/logger.hpp"

static constexpr auto Logger = Paper::ConstLoggerContext(MOD_ID);

#define INFO(...) Logger.info(__VA_ARGS__)
#define DEBUG(...) Logger.debug(__VA_ARGS__)
#define ERROR(...) Logger.error(__VA_ARGS__)
#define WARNING(...) Logger.warn(__VA_ARGS__)
#define CRITICAL(...) Logger.critical(__VA_ARGS__)


