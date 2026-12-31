/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <string>
#include <string_view>

#include <fmt/core.h>
#include <fmt/format.h>


/**
 * Contains support for logging.
 */
namespace logger {

/**
 * Initialise logging.
 */
void initialise(const std::string &filename = "");

/**
 * Log a message.
 */
void message(std::string_view m) noexcept;

/**
 * Logging active?
 */
bool is_active() noexcept;

/**
 * Log a message using fmt format
 */

template <typename... Args>
void message(fmt::format_string<Args...> fmt_str, Args &&...args) {
  if (!is_active())
    return;

  auto formatted = fmt::format(fmt_str, std::forward<Args>(args)...);
  message(formatted);
}
}

#endif /* LOGGER_HPP */
