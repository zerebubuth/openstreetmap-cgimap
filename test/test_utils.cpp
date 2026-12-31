/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

/* -*- coding: utf-8 -*- */
#include "cgimap/util.hpp"

#include <catch2/catch_test_macros.hpp>

#include "cgimap/backend/apidb/pqxx_string_traits.hpp"

#if PQXX_VERSION_MAJOR >= 8
TEST_CASE("pqxx_array_string_traits", "[pqxx][nodb]") {
  const auto escaped = escape("ab\\c\\\"d1'234");
  CHECK(pqxx::to_string(std::vector<std::string>{escaped}) == "{" + escaped + "}");
  CHECK(pqxx::to_string(std::vector<int64_t>{1, 2, 3}) == "{1,2,3}");
}
#endif

TEST_CASE("util_escape", "[util]") {
  CHECK(escape("") == "\"\"");
  CHECK(escape("abcd1234") == "\"abcd1234\"");
  CHECK(escape("ab\\\\c\\\"d1'234") == "\"ab\\\\\\\\c\\\\\\\"d1'234\"");
}

TEST_CASE("util_join_comma_separated", "[util]") {
  CHECK(to_string<std::vector<int>>({}) == "");
  CHECK(to_string<std::vector<int>>({1}) == "1");
  CHECK(to_string<std::vector<int>>({1, 2, 3, 4}) == "1,2,3,4");
}

TEST_CASE("util_parse_ruby_number", "[util]") {
  SECTION("Valid number") {
    CHECK(parse_ruby_number<int>("1") == 1);
    CHECK(parse_ruby_number<int>("235678") == 235678);
    CHECK(parse_ruby_number<int>("-1") == -1);
    CHECK(parse_ruby_number<uint32_t>("123") == 123);
  }

  SECTION("Number prefix") {
    CHECK(parse_ruby_number<uint32_t>("123abc") == 123);
    CHECK(parse_ruby_number<uint32_t>("1 2") == 1);
  }

  SECTION("Invalid numbers") {
    CHECK(parse_ruby_number<uint32_t>("-1") == 0);
    CHECK(parse_ruby_number<int>("9999999999999999999999999") == 0);
    CHECK(parse_ruby_number<uint32_t>("abc123") == 0);
    CHECK(parse_ruby_number<uint32_t>("0x123") == 0);
  }
}
