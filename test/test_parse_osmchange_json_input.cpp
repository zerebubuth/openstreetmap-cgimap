/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2023 by the CGImap developer community.
 * For a full list of authors see the git log.
 */

#include "cgimap/api06/changeset_upload/osmchange_json_input_format.hpp"
#include "cgimap/api06/changeset_upload/parser_callback.hpp"
#include "cgimap/http.hpp"
#include "cgimap/options.hpp"

#include <list>
#include <memory>
#include <sstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

class Test_Parser_Callback : public api06::Parser_Callback {

public:
  Test_Parser_Callback() = default;

  void start_document() override { start_executed = true; }

  void end_document(bool osmchange_changeset_close) override {
    end_executed = true;
    changeset_close = osmchange_changeset_close;
    REQUIRE(nodes.empty());
    REQUIRE(ways.empty());
    REQUIRE(relations.empty());
  }

  void process_node(const api06::Node &n, operation op,
                    bool if_unused) override {
    if (nodes.empty())
      return;

    auto const &[n_expected, op_expected, if_unused_expected] = nodes.front();

    REQUIRE(n_expected == n);
    REQUIRE(op == op_expected);
    REQUIRE(if_unused == if_unused_expected);

    nodes.pop_front();
  }

  void process_way(const api06::Way &w, operation op, bool if_unused) override {
    if (ways.empty())
      return;

    auto const &[w_expected, op_expected, if_unused_expected] = ways.front();

    REQUIRE(w_expected == w);
    REQUIRE(op == op_expected);
    REQUIRE(if_unused == if_unused_expected);

    ways.pop_front();
  }

  void process_relation(const api06::Relation &r, operation op,
                        bool if_unused) override {
    if (relations.empty())
      return;

    auto const &[r_expected, op_expected, if_unused_expected] =
        relations.front();

    REQUIRE(r_expected == r);
    REQUIRE(op == op_expected);
    REQUIRE(if_unused == if_unused_expected);

    relations.pop_front();
  }

  bool start_executed{ false };
  bool end_executed{ false };
  bool changeset_close{false};

  using node_tuple = std::tuple<api06::Node, operation, bool>;
  using way_tuple = std::tuple<api06::Way, operation, bool>;
  using relation_tuple = std::tuple<api06::Relation, operation, bool>;

  std::list<node_tuple> nodes;
  std::list<way_tuple> ways;
  std::list<relation_tuple> relations;
};

class global_settings_test_class : public global_settings_default {

public:
  std::optional<uint32_t> get_relation_max_members() const override {
    return m_relation_max_members;
  }

  std::optional<uint32_t> get_element_max_tags() const override {
    return m_element_max_tags;
  }

  std::optional<uint32_t> m_relation_max_members{};
  std::optional<uint32_t> m_element_max_tags{};
};

std::string repeat(const std::string &input, size_t num) {
  std::ostringstream os;
  std::fill_n(std::ostream_iterator<std::string>(os), num, input);
  return os.str();
}

std::string repeat_json_unicode(size_t num) { return repeat("😎", num); }

void process_testmsg(const std::string &payload, Test_Parser_Callback &cb) {

  std::setlocale(LC_ALL, "C.UTF-8");

  api06::OSMChangeJSONParser parser(cb);
  parser.process_message(payload);

  REQUIRE(cb.start_executed);
  REQUIRE(cb.end_executed);
}

void process_testmsg(const std::string &payload) {

  Test_Parser_Callback cb{};
  process_testmsg(payload, cb);
}

// OSMCHANGE STRUCTURE TESTS

TEST_CASE("Invalid JSON", "[osmchange][json]") {
  auto i = GENERATE(R"(
    {}
  )",
                    R"(bla)");
  REQUIRE_THROWS_AS(process_testmsg(i), http::bad_request);
}

TEST_CASE("Close changeset", "[osmchange][json]") {
  Test_Parser_Callback cb{};
  process_testmsg(
      R"(
      {
        "version": "0.6",
        "close-changeset": true,
        "osmChange": [
          {
            "type": "node",
            "visible": true,
            "changeset": 858,
            "id": -1,
            "lat": 1,
            "lon": 2,
            "version": 0
          }
        ]
      })",
      cb);
  REQUIRE(cb.changeset_close);
}

TEST_CASE("Don't close changeset by default", "[osmchange][json]") {
  Test_Parser_Callback cb{};
  process_testmsg(
      R"(
      {
        "version": "0.6",
        "osmChange": [
          {
            "type": "node",
            "visible": true,
            "changeset": 858,
            "id": -1,
            "lat": 1,
            "lon": 2,
            "version": 0
          }
        ]
      })",
      cb);
  REQUIRE_FALSE(cb.changeset_close);
}

TEST_CASE("Unsupported JSON API version", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.7",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 1,
                  "lon": 2,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Empty osmChange array", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg(R"(
        {
          "version": "0.6",
          "osmChange": []
        }
      )"),
                    http::bad_request);
}

TEST_CASE("Unknown element type", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "area",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Negative element version", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": 123,
                  "lat": 1,
                  "lon": 2,
                  "version": -1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("if-unused on create", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "if-unused": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 1,
                  "lon": 2,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

// NODE TESTS

TEST_CASE("Create empty node without details", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(R"(
        {
          "osmChange": [
            {
              "type": "node",
              "version": 1
            }
          ]
        }
      )"),
                    http::bad_request);
}

TEST_CASE("Create node, details except changeset info missing",
          "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "osmChange": [
                {
                  "type": "node",
                  "version": 1,
                  "changeset": 1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, lat lon missing", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "osmChange": [
                {
                  "type": "node",
                  "version": 1,
                  "changeset": 12,
                  "id": -1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, invisible", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": false,
                  "changeset": 858,
                  "id": -1,
                  "lat": 1,
                  "lon": 2,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node with way nodes", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 1,
                  "lon": 2,
                  "version": 0,
                  "nodes": [
                    -2
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node with relation members", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 1,
                  "lon": 2,
                  "version": 0,
                  "members": [
                    {
                      "type": "node",
                      "ref": -2,
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, lat missing", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lon": 2,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, lon missing", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 2,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, lat outside range", "[osmchange][node][json]") {
  auto i = GENERATE(R"(90.01)", R"(-90.01)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": {},
                "lon": 2,
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, lon outside range", "[osmchange][node][json]") {
  auto i = GENERATE(R"(180.01)", R"(-180.01)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": 90,
                "lon": {},
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, lat float overflow", "[osmchange][node][json]") {
  auto i = GENERATE(R"(9999999999999999999999999999999999999999999999.01)",
                    R"(-9999999999999999999999999999999999999999999999.01)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": {},
                "lon": 2,
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, lon float overflow", "[osmchange][node][json]") {
  auto i = GENERATE(R"(9999999999999999999999999999999999999999999999.01)",
                    R"(-9999999999999999999999999999999999999999999999.01)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": 90,
                "lon": {},
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, lat non-finite float", "[osmchange][node][json]") {
  auto i = GENERATE(R"(nan)", R"(-nan)", R"(Inf)", R"(-Inf)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": "{}",
                "lon": 2,
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, lon non-finite float", "[osmchange][node][json]") {
  auto i = GENERATE(R"(nan)", R"(-nan)", R"(Inf)", R"(-Inf)");
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": 90,
                "lon": "{}",
                "version": 0
              }}
            ]
              }})",
                        i)),
                    http::bad_request);
}

TEST_CASE("Create node, changeset missing", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "id": -1,
                  "lat": -90,
                  "lon": -180,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create valid node", "[osmchange][node][json]") {
  auto i = GENERATE(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": 90,
              "lon": 180,
              "version": 0
            }
          ]
        }
      )",
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": -90,
              "lon": -180,
              "version": 0
            }
          ]
        }
      )");
  REQUIRE_NOTHROW(process_testmsg(i));
}

TEST_CASE("Modify node, missing version", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": 123,
                  "lat": 90,
                  "lon": 180
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Modify node, invalid version", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "version": 0,
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete node", "[osmchange][node][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "node",
              "visible": false,
              "changeset": 858,
              "version": 1,
              "id": 123
            }
          ]
        }
      )"));
}

TEST_CASE("Delete node, if-unused", "[osmchange][node][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "node",
              "visible": false,
              "if-unused": true,
              "changeset": 858,
              "version": 1,
              "id": 123
            }
          ]
        }
      )"));
}

TEST_CASE("Delete node, missing version", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": false,
                  "changeset": 858,
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete node, invalid version", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": false,
                  "changeset": 858,
                  "version": 0,
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete node, missing id", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": false,
                  "changeset": 858,
                  "version": 1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, extra xml nested inside tag",
          "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": -90,
                  "lon": -180,
                  "version": 0,
                  "tags": {
                    "key": {
                      "nested": true
                    }
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, empty tag key", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": -1,
                  "lon": 2,
                  "version": 0,
                  "tags": {
                    "": "value"
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, empty tag value", "[osmchange][node][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": -1,
              "lon": 2,
              "version": 0,
              "tags": {
                "key": ""
              }
            }
          ]
        }
      )"));
}

TEST_CASE("Create node, tag without value", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": -1,
                  "lon": 2,
                  "version": 0,
                  "tags": {
                    "key": null
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, tag without key", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": -1,
                  "lon": 2,
                  "version": 0,
                  "tags": {
                    "": "value"
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, tag value with <= 255 unicode characters",
          "[osmchange][node][json]") {
  for (int i = 0; i <= 255; i++) {
    auto v = repeat_json_unicode(i);
    auto payload = fmt::format(
        R"(
        {{
          "version": "0.6",
          "osmChange": [
            {{
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": -1,
              "lon": 2,
              "version": 0,
              "tags": {{
                "key": "{}"
              }}
            }}
          ]
        }})",
        v);
    CAPTURE(payload);
    REQUIRE_NOTHROW(process_testmsg(payload));
  }
}

TEST_CASE("Create node, tag value with > 255 unicode characters",
          "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": -1,
                "lon": 2,
                "version": 0,
                "tags": {{
                  "key": "{}"
                }}
              }}
            ]
          }})",
                        repeat_json_unicode(256))),
                    http::bad_request);
}

TEST_CASE("Create node, tag key with <= 255 unicode characters",
          "[osmchange][node][json]") {
  for (int i = 1; i <= 255; i++) {
    auto v = repeat_json_unicode(i);
    auto payload = fmt::format(
        R"(
        {{
          "version": "0.6",
          "osmChange": [
            {{
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": -1,
              "lon": 2,
              "version": 0,
              "tags": {{
                "{}": "value"
              }}
            }}
          ]
        }})",
        v);
    REQUIRE_NOTHROW(process_testmsg(payload));
  }
}

TEST_CASE("Create node, tag key with > 255 unicode characters",
          "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "node",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "lat": -1,
                "lon": 2,
                "version": 0,
                "tags": {{
                  "{}": "value"
                }}
              }}
            ]
          }})",
                        repeat_json_unicode(256))),
                    http::bad_request);
}

// NODE: INVALID ARGUMENTS, OUT OF RANGE VALUES
TEST_CASE("Modify node, invalid version number", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "version": "a",
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Modify node, version too large", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "version": 999999999999999999999999999999999999,
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Modify node, version negative", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "version": -1,
                  "id": 123
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, invalid changeset number", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": "a",
                  "id": -1,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, changeset number too large",
          "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 999999999999999999999999999999999999,
                  "id": -1,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, changeset number zero", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 0,
                  "id": -1,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, changeset number negative", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": -1,
                  "id": -1,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, longitude not numeric", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": 90,
                  "lon": "a",
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, latitude not numeric", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": "a",
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, invalid id", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "id": "a",
                  "changeset": 1,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, id too large", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 1,
                  "id": 999999999999999999999999999999999999,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create node, id zero", "[osmchange][node][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "node",
                  "visible": true,
                  "changeset": 1,
                  "id": 0,
                  "lat": 1,
                  "lon": 0,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

// WAY TESTS

TEST_CASE("Create way, no details", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "way",
              "visible": true,
              "nodes": []
            }
          ]
        }
      )"),
                    http::bad_request);
}

TEST_CASE("Create way with latitude", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "lat": 1,
                  "nodes": [
                    -1
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way with longitude", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "lon": 2,
                  "nodes": [
                    -1
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way with relation members", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "nodes": [
                    -1
                  ],
                  "members": [
                    {
                      "type": "node",
                      "ref": -2,
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, only changeset", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 123,
                  "nodes": [],
                  "id": -1,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, missing changeset", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "id": -1,
                  "nodes": [
                    -1
                  ],
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, missing node ref", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "nodes": []
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, node refs < max way nodes", "[osmchange][way][json]") {
  std::string node_refs{ "[" };
  for (uint32_t i = 1; i <= global_settings::get_way_max_nodes(); i++) {
    if (i > 1)
      node_refs += ',';
    node_refs += fmt::format(R"(-{})", i);
    auto payload =
        R"({"version":"0.6","osmChange":[{"type":"way","visible":true,"changeset":858,"id":-1,"version":0,"nodes":)" +
        node_refs + R"(]}]})";
    REQUIRE_NOTHROW(process_testmsg(payload));
  }
}

TEST_CASE("Create way, node refs >= max way nodes", "[osmchange][way][json]") {
  std::string node_refs{ "[" };
  for (uint32_t i = 1; i <= global_settings::get_way_max_nodes(); i++)
    node_refs +=
        fmt::format(R"({}{})", i == 1 ? "" : ",", -static_cast<int64_t>(i));
  for (uint32_t j = global_settings::get_way_max_nodes() + 1;
       j < global_settings::get_way_max_nodes() + 10; ++j) {
    node_refs += fmt::format(R"(,-{})", j);
    auto payload =
        R"({"version":"0.6","osmChange":[{"type":"way","visible":true,"changeset":858,"id":-1,"version":0,"nodes":)" +
        node_refs + R"(]}]})";
    REQUIRE_THROWS_AS(process_testmsg(payload), http::bad_request);
  }
}

TEST_CASE("Create way, with tags", "[osmchange][way][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "way",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "version": 0,
              "nodes": [
                -1
              ],
              "tags": {
                "key": "value"
              }
            }
          ]
        }
      )"));
}

TEST_CASE("Create way, node ref not numeric", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "nodes": [
                    "a"
                  ],
                  "tags": {
                    "key": "value"
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, node ref too large", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "nodes": [
                    999999999999999999999
                  ],
                  "tags": {
                    "key": "value"
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, invalid zero node ref", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "nodes": [
                    0
                  ],
                  "tags": {
                    "key": "value"
                  }
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create way, node ref missing", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
          {
            "version": "0.6",
            "osmChange": [
              {
                "type": "way",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "version": 0,
                "nodes": [1, ""],
                "tags": {
                  "key": "value"
                }
              }
            ]
          })"),
                    http::bad_request);
}

TEST_CASE("Delete way, no version", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": false,
                  "changeset": 858,
                  "id": -1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete way, no id", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": false,
                  "changeset": 858,
                  "version": 1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete way, no changeset", "[osmchange][way][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "way",
                  "visible": false,
                  "id": -1,
                  "version": 1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete way", "[osmchange][way][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "way",
              "visible": false,
              "changeset": 858,
              "id": -1,
              "version": 1
            }
          ]
        }
      )"));
}

// RELATION TESTS

TEST_CASE("Create relation, missing members", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, empty members", "[osmchange][relation][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "relation",
              "visible": true,
              "changeset": 972,
              "id": -1,
              "version": 0,
              "members": []
            }
          ]
        }
      )"));
}

TEST_CASE("Create relation with latitude", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "lat": 1,
                  "members": []
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation with longitude", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "lon": 2,
                  "members": []
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation with way nodes", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "nodes": [
                    -1
                  ],
                  "members": []
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, id missing", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "version": 0,
                  "members": [
                    {
                      "type": "node",
                      "ref": 1,
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, member ref missing",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "type": "node",
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, no member role", "[osmchange][relation][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "relation",
              "visible": true,
              "changeset": 972,
              "id": -1,
              "version": 0,
              "members": [
                {
                  "type": "node",
                  "ref": -1
                }
              ]
            }
          ]
        }
      )"));
}

TEST_CASE("Create relation, member type missing",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "role": "stop",
                      "ref": -1
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, invalid member type",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "type": "bla",
                      "role": "stop",
                      "ref": -1
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, invalid member ref",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "type": "node",
                      "ref": "a",
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, invalid member ref zero",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "type": "way",
                      "ref": 0,
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, member ref too large",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": true,
                  "changeset": 972,
                  "id": -1,
                  "version": 0,
                  "members": [
                    {
                      "type": "relation",
                      "ref": 99999999999999999999999999999999,
                      "role": "stop"
                    }
                  ]
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Create relation, role with <= 255 unicode characters",
          "[osmchange][relation][json]") {
  for (int i = 1; i <= 255; i++) {
    auto v = repeat_json_unicode(i);
    auto payload = fmt::format(
        R"(
        {{
          "version": "0.6",
          "osmChange": [
            {{
              "type": "relation",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "version": 0,
              "members": [
                {{
                  "type": "node",
                  "role": "{}",
                  "ref": 123
                }}
              ]
            }}
          ]
        }})",
        v);
    REQUIRE_NOTHROW(process_testmsg(payload));
  }
}

TEST_CASE("Create relation, role with > 255 unicode characters",
          "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                        R"(
          {{
            "version": "0.6",
            "osmChange": [
              {{
                "type": "relation",
                "visible": true,
                "changeset": 858,
                "id": -1,
                "version": 0,
                "members": [
                  {{
                    "type": "node",
                    "role": "{}",
                    "ref": 123
                  }}
                ]
              }}
            ]
          }})",
                        repeat_json_unicode(256))),
                    http::bad_request);
}

TEST_CASE("Delete relation, no version", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": false,
                  "changeset": 972,
                  "id": -1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete relation, no id", "[osmchange][relation][json]") {
  REQUIRE_THROWS_AS(process_testmsg(
                        R"(
            {
              "version": "0.6",
              "osmChange": [
                {
                  "type": "relation",
                  "visible": false,
                  "changeset": 972,
                  "version": 1
                }
              ]
            }
          )"),
                    http::bad_request);
}

TEST_CASE("Delete relation", "[osmchange][relation][json]") {
  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "osmChange": [
            {
              "type": "relation",
              "visible": false,
              "changeset": 972,
              "id": 123456,
              "version": 1
            }
          ]
        }
      )"));
}

// INVALID DATA TESTS

TEST_CASE("Invalid data", "[osmchange][json]") {
  REQUIRE_THROWS_AS(process_testmsg("\x3C\x00\x00\x00\x00\x0A\x01\x00"),
                    http::bad_request);
}

// LARGE MESSAGE TESTS

TEST_CASE("Very large JSON message", "[osmchange][node][json]") {

  // Test JSON processing with a very large message
  std::stringstream s;

  s << R"(
      {
        "version": "0.6",
        "generator": "demo",
        "osmChange": [
     )";

  Test_Parser_Callback cb{};

  for (int i = 1; i < 100000; i++) {

    if (i > 1) {
      s << ",\n";
    }

    api06::Node node;
    node.set_id(-i);
    node.set_changeset(123);
    node.add_tags({ { "some key", "some value" } });

    switch (i % 3) {
    case 0:
      node.set_lat(1);
      node.set_lon(2);
      node.set_version(
          0); // operation create forces version 0, regardless of JSON contents

      cb.nodes.emplace_back(node, operation::op_create, false);

      s << fmt::format(R"(
          {{
            "type": "node",
            "version": 0,
            "id": {},
            "visible": true,
            "lat": 1,
            "lon": 2,
            "changeset": 123,
            "tags": {{
              "some key": "some value"
            }}
          }}
         )",
                       -i);

      break;

    case 1:
      node.set_lat(1);
      node.set_lon(2);
      node.set_version(1);

      cb.nodes.emplace_back(node, operation::op_modify, false);

      s << fmt::format(R"(
          {{
            "type": "node",
            "visible": true,
            "id": {},
            "lat": 1,
            "lon": 2,
            "version": 1,
            "changeset": 123,
            "tags": {{
              "some key": "some value"
            }}
          }}
         )",
                       -i);
      break;

    case 2:
      node.set_version(1);
      cb.nodes.emplace_back(node, operation::op_delete, true);

      s << fmt::format(R"(
          {{
            "type": "node",
            "id": {},
            "version": 1,
            "visible": false,
            "changeset": 123,
            "tags": {{
              "some key": "some value"
            }}
          }}
         )",
                       -i);

      break;
    }
  }

  s << R"(
        ]
      }
    )";

  REQUIRE_NOTHROW(process_testmsg(s.str(), cb));
}

// OBJECT LIMIT TESTS

TEST_CASE("Create node, tags < max tags", "[osmchange][node][json]") {
  auto test_settings = std::make_unique<global_settings_test_class>();
  test_settings->m_element_max_tags = 50;

  global_settings::set_configuration(std::move(test_settings));
  REQUIRE(global_settings::get_element_max_tags());

  std::string tags{ "{" };
  for (uint32_t i = 1; i <= global_settings::get_element_max_tags(); i++) {
    if (i > 1)
      tags += ",";
    tags += fmt::format(R"( "amenity_{}":"cafe" )", i);
    REQUIRE_NOTHROW(process_testmsg(fmt::format(
        R"(
        {{
          "version": "0.6",
          "osmChange": [
            {{
              "type": "node",
              "visible": true,
              "changeset": 858,
              "id": -1,
              "lat": -1,
              "lon": 2,
              "version": 0,
              "tags": {}
            }}
          ]
        }})",
        tags + "}")));
  }
}

TEST_CASE("Create node, tags >= max tags", "[osmchange][node][json]") {
  auto test_settings = std::make_unique<global_settings_test_class>();
  test_settings->m_element_max_tags = 50;

  global_settings::set_configuration(std::move(test_settings));
  REQUIRE(global_settings::get_element_max_tags());

  std::string tags{ "{" };
  for (uint32_t i = 1; i <= *global_settings::get_element_max_tags(); i++)
    tags += fmt::format(R"({} "amenity_{}":"cafe" )", i == 1 ? "" : ",", i);
  for (uint32_t j = *global_settings::get_element_max_tags() + 1;
       j < *global_settings::get_element_max_tags() + 10; ++j) {
    tags += fmt::format(R"(, "amenity_{}":"cafe" )", j);
    REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                          R"(
            {{
              "version": "0.6",
              "osmChange": [
                {{
                  "type": "node",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "lat": -1,
                  "lon": 2,
                  "version": 0,
                  "tags": {}
                }}
              ]
            }})",
                          tags + "}")),
                      http::bad_request);
  }
}

TEST_CASE("Create relation, members < max members",
          "[osmchange][relation][json]") {
  auto test_settings = std::make_unique<global_settings_test_class>();
  test_settings->m_relation_max_members = 32000;

  global_settings::set_configuration(std::move(test_settings));
  REQUIRE(global_settings::get_relation_max_members());

  std::string members{ "[" };
  for (uint32_t i = 0; i < *global_settings::get_relation_max_members(); i++) {
    if (i > 0)
      members += ',';
    members += R"(
      {
        "type": "node",
        "role": "demo",
        "ref": 123
      }
    )";
  }
  REQUIRE_NOTHROW(process_testmsg(fmt::format(
      R"(
      {{
        "version": "0.6",
        "osmChange": [
          {{
            "type": "relation",
            "visible": true,
            "changeset": 858,
            "id": -1,
            "version": 0,
            "members": {}
          }}
        ]
      }})",
      members + "]")));
}

TEST_CASE("Create relation, members >= max members",
          "[osmchange][relation][json]") {
  auto test_settings = std::make_unique<global_settings_test_class>();
  test_settings->m_relation_max_members = 32000;

  global_settings::set_configuration(std::move(test_settings));
  REQUIRE(global_settings::get_relation_max_members());

  std::string members{ "[" };
  for (uint32_t i = 0; i < *global_settings::get_relation_max_members(); i++) {
    if (i > 0)
      members += ',';
    members += R"(
      {
        "type": "node",
        "role": "demo",
        "ref": 123
      }
    )";
  }
  for (uint32_t j = *global_settings::get_relation_max_members() + 1;
       j < *global_settings::get_relation_max_members() + 3; ++j) {
    members += R"(,
      {
        "type": "node",
        "role": "demo",
        "ref": 123
      }
    )";
    REQUIRE_THROWS_AS(process_testmsg(fmt::format(
                          R"(
            {{
              "version": "0.6",
              "osmChange": [
                {{
                  "type": "relation",
                  "visible": true,
                  "changeset": 858,
                  "id": -1,
                  "version": 0,
                  "members": {}
                }}
              ]
            }})",
                          members + "]")),
                      http::bad_request);
  }
}

TEST_CASE("Create node", "[osmchange][node][json]") {

  Test_Parser_Callback cb{};
  api06::Node node;
  node.set_id(-1);
  node.set_lat(42.7957187);
  node.set_lon(13.5690032);
  node.set_changeset(124176968);
  node.set_version(
      0); // operation create forces version 0, regardless of JSON contents
  node.add_tags(
      { { "man_made", "mast" }, { "name", "Monte Piselli - San Giacomo" } });

  cb.nodes.emplace_back(node, operation::op_create, false);

  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "generator": "demo",
          "osmChange": [
            {
              "type": "node",
              "version": 0,
              "visible": true,
              "id": -1,
              "lat": 42.7957187,
              "lon": 13.5690032,
              "changeset": 124176968,
              "tags": {
                "man_made": "mast",
                "name": "Monte Piselli - San Giacomo"
              }
            }
          ]
        }
      )",
      cb));
}

TEST_CASE("Create way", "[osmchange][way][json]") {

  Test_Parser_Callback cb{};
  api06::Way way;
  way.set_id(-1);
  way.set_changeset(124176968);
  way.set_version(
      0); // operation create forces version 0, regardless of JSON contents
  way.add_way_nodes({ 1, 2, 3, 4 });
  way.add_tags({ { "highway", "residential" }, { "name", "Via Monte" } });

  cb.ways.emplace_back(way, operation::op_create, false);

  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "generator": "demo",
          "osmChange": [
            {
              "type": "way",
              "version": 0,
              "visible": true,
              "id": -1,
              "changeset": 124176968,
              "nodes": [
                1,
                2,
                3,
                4
              ],
              "tags": {
                "highway": "residential",
                "name": "Via Monte"
              }
            }
          ]
        }
      )",
      cb));
}

TEST_CASE("Create relation", "[osmchange][relation][json]") {

  Test_Parser_Callback cb{};
  api06::Relation rel;
  rel.set_id(-1);
  rel.set_changeset(124176968);
  rel.set_version(
      0); // operation create forces version 0, regardless of JSON contents
  rel.add_tags({ { "route", "bus" }, { "ref", "23" } }); // last ref tag wins
  rel.add_members({ { "Node", -1, "stop" },
                    { "Way", -2, "" },
                    { "Relation", -3, "parent" } });

  cb.relations.emplace_back(rel, operation::op_create, false);

  REQUIRE_NOTHROW(process_testmsg(
      R"(
        {
          "version": "0.6",
          "generator": "demo",
          "osmChange": [
            {
              "type": "relation",
              "version": 0,
              "visible": true,
              "id": -1,
              "changeset": 124176968,
              "members": [
                {
                  "type": "Node",
                  "ref": -1,
                  "role": "stop"
                },
                {
                  "type": "Way",
                  "ref": -2
                },
                {
                  "type": "Relation",
                  "ref": -3,
                  "role": "parent"
                }
              ],
              "tags": {
                "ref": "23",
                "route": "bus"
              }
            }
          ]
        }
      )",
      cb));
}
