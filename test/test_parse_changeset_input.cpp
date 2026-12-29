/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#include "cgimap/api06/changeset_upload/changeset_json_input_format.hpp"
#include "cgimap/api06/changeset_upload/changeset_xml_input_format.hpp"

#include <sstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

namespace {

  std::string repeat(const std::string &input, size_t num) {
    std::ostringstream os;
    std::fill_n(std::ostream_iterator<std::string>(os), num, input);
    return os.str();
  }

}

std::map<std::string, std::string> process_xml_testmsg(const std::string &payload) {

  std::setlocale(LC_ALL, "C.UTF-8");
  api06::ChangesetXMLParser parser{};
  return parser.process_message(payload);
}

std::map<std::string, std::string> process_json_testmsg(const std::string &payload) {
  std::setlocale(LC_ALL, "C.UTF-8");
  api06::ChangesetJSONParser parser{};
  return parser.process_message(payload);
}


TEST_CASE("Invalid XML", "[changeset]") {
  auto i = GENERATE(R"(<osm>)",
                    R"(<invalid>)",
                    R"(bla)",
                    R"(<osm><invalid/></osm>)",
                    R"(<osm><changeset><invalid/></changeset></osm>)",
                    R"(<osm><changeset><tag/></changeset></osm>)",
                    "");
  REQUIRE_THROWS_AS(process_xml_testmsg(i), http::bad_request);
}


TEST_CASE("Invalid XML - empty key", "[changeset]") {
  REQUIRE_THROWS_AS(process_xml_testmsg(R"(<osm><changeset><tag k="" v="val"/></changeset></osm>)"), http::bad_request);
}

TEST_CASE("Missing changeset tag", "[changeset]") {
  REQUIRE_THROWS_AS(process_xml_testmsg(R"(<osm/>)"), http::bad_request);
}

TEST_CASE("Changeset without tags", "[changeset]") {
  std::map<std::string, std::string> tags;
  REQUIRE_NOTHROW(tags = process_xml_testmsg(R"(<osm><changeset/></osm>)"));
  CHECK(tags.empty());
}

TEST_CASE("Changeset with multiple identical tags", "[changeset]") {
   std::map<std::string, std::string> tags;
   REQUIRE_NOTHROW( tags = process_xml_testmsg(R"(<osm>
                     <changeset>
                          <tag k="key1" v="val1"/>
                          <tag k="key2" v="val2"/>
                          <tag k="key1" v="val1NEW"/>
                      </changeset>
                 </osm>)"));

   CHECK(tags.size() == 2);
   CHECK(tags["key1"] == "val1NEW");
}

TEST_CASE("Changeset with multiple changeset tags and identical tags", "[changeset]") {

  std::map<std::string, std::string> tags;
  REQUIRE_NOTHROW( tags = process_xml_testmsg(R"(<osm>
                    <changeset>
                         <tag k="key1" v="val1"/>
                         <tag k="key2" v="val2"/>
                    </changeset>
                    <changeset>
                         <tag k="key1" v="val1NEW"/>
                     </changeset>
                  </osm>)"));

  CHECK(tags.size() == 2);
  CHECK(tags["key1"] == "val1NEW");
}

TEST_CASE("Tag: Key without value", "[changeset]") {
  REQUIRE_THROWS_AS(process_xml_testmsg(R"(<osm><changeset><tag k="key"/></changeset></osm>)"), http::bad_request);
}

TEST_CASE("Tag: Value without key", "[changeset]") {
  REQUIRE_THROWS_AS(process_xml_testmsg(R"(<osm><changeset><tag v="value"/></changeset></osm>)"), http::bad_request);
}

TEST_CASE("Tag: Key with max 255 unicode characters, <= 255", "[changeset]") {
  for (int i = 1; i <= 255; i++) {
    auto v = repeat("😎", i);
    REQUIRE_NOTHROW(process_xml_testmsg(
        fmt::format( R"(<osm><changeset><tag k="{}" v="value"/></changeset></osm>)", v)));
  }
}

TEST_CASE("Tag: Key with max 255 unicode characters, > 255", "[changeset]") {
  REQUIRE_THROWS_MATCHES(process_xml_testmsg(
      fmt::format( R"(<osm><changeset><tag k="{}" v="value"/></changeset></osm>)", repeat("😎", 256))),
    http::bad_request, Catch::Matchers::Message("Key has more than 255 unicode characters at line 1, column 292"));
}


TEST_CASE("Tag: Value with max 255 unicode characters, <= 255", "[changeset]") {
  for (int i = 1; i <= 255; i++) {
    auto v = repeat("😎", i);
    REQUIRE_NOTHROW(process_xml_testmsg(
        fmt::format( R"(<osm><changeset><tag k="key" v="{}"/></changeset></osm>)", v)));
  }
}

TEST_CASE("Tag: Value with max 255 unicode characters, > 255", "[changeset]") {
  REQUIRE_THROWS_MATCHES(process_xml_testmsg(
      fmt::format( R"(<osm><changeset><tag k="key" v="{}"/></changeset></osm>)", repeat("😎", 256))),
    http::bad_request, Catch::Matchers::Message("Value has more than 255 unicode characters at line 1, column 290"));
}

TEST_CASE("Invalid JSON", "[changeset][json]") {
  auto payload = GENERATE(R"(bla)",
                          R"({)",
                          R"({\"changeset\":)",
                          R"(null)",
                          R"({})",
                          R"({\"changeset\":null})",
                          R"({\"changeset\":[]})");
  REQUIRE_THROWS_AS(process_json_testmsg(payload), http::bad_request);
}

TEST_CASE("Changeset JSON without tags", "[changeset][json]") {
  CHECK(process_json_testmsg(R"({"changeset":{}})").empty());
  CHECK(process_json_testmsg(R"({"changeset":{"tags":{}}})").empty());
}

TEST_CASE("Changeset JSON with tags", "[changeset][json]") {
  const auto tags = process_json_testmsg(
      R"({"changeset":{"tags":{"comment":"Just adding some streetnames","created_by":"CGImap"}}})");

  REQUIRE(tags.size() == 2);
  CHECK(tags.at("comment") == "Just adding some streetnames");
  CHECK(tags.at("created_by") == "CGImap");
}

TEST_CASE("Changeset JSON rejects invalid tag types", "[changeset][json]") {
  REQUIRE_THROWS_AS(
      process_json_testmsg(R"({"changeset":{"tags":{"comment":123}}})"),
      http::bad_request);
  REQUIRE_THROWS_AS(
      process_json_testmsg(R"({"changeset":{"tags":[]}})"),
      http::bad_request);
  REQUIRE_THROWS_AS(
      process_json_testmsg(R"({"changeset":{"tags":null}})"),
      http::bad_request);
}

TEST_CASE("Changeset JSON empty key", "[changeset][json]") {
  REQUIRE_THROWS_AS(
      process_json_testmsg(R"({"changeset":{"tags":{"":"value"}}})"),
      http::bad_request);
}

TEST_CASE("Changeset JSON tag key length", "[changeset][json]") {
  for (const auto key_length : {255, 256}) {
    const auto key = repeat("😎", key_length);
    const auto payload = fmt::format(R"({{"changeset":{{"tags":{{"{}":"value"}}}}}})", key);

    if (key_length == 255) {
      REQUIRE_NOTHROW(process_json_testmsg(payload));
    } else {
      REQUIRE_THROWS_AS(process_json_testmsg(payload), http::bad_request);
    }
  }
}

TEST_CASE("Changeset JSON tag value length", "[changeset][json]") {
  for (const auto value_length : {255, 256}) {
    const auto value = repeat("😎", value_length);
    const auto payload = fmt::format(R"({{"changeset":{{"tags":{{"key":"{}"}}}}}})", value);

    if (value_length == 255) {
      REQUIRE_NOTHROW(process_json_testmsg(payload));
    } else {
      REQUIRE_THROWS_AS(process_json_testmsg(payload), http::bad_request);
    }
  }
}

TEST_CASE("Changeset JSON ignores unknown fields", "[changeset][json]") {
  const auto tags = process_json_testmsg(
      R"({"changeset":{"tags":{"comment":"test"},"unknown":true},"unknown":1})");

  REQUIRE(tags.size() == 1);
  CHECK(tags.at("comment") == "test");
}

