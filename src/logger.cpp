/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#include <chrono>
#include <ctime>
#include <fstream>
#include <ostream>
#include <memory>
#include <unistd.h>

#include "cgimap/logger.hpp"

namespace logger {

static std::unique_ptr<std::ostream> stream;
static pid_t pid;

void initialise(const std::string &filename) {
  if (filename.empty()) {
    stream.reset();
    return;
  }
  stream = std::make_unique<std::ofstream>(filename, std::ios_base::out | std::ios_base::app);
  pid = getpid();
}

void message(std::string_view m) noexcept {

  if (stream) {
    const auto now = std::chrono::system_clock::now();
    const auto t   = std::chrono::system_clock::to_time_t(now);

    std::tm* tm = std::gmtime(&t);

    char buf[32];
    std::strftime(buf, sizeof(buf), "%FT%T", tm);

    *stream << fmt::format("[{} #{}] {}", buf, pid, m) << std::endl;
  }
}

bool is_active() noexcept {
  return (!!stream);
}

}