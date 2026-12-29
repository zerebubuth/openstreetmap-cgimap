/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#include <fmt/core.h>

#include <sys/time.h>
#include <cstdio>

#include "test_formatter.hpp"
#include "test_database.hpp"
#include "test_request.hpp"
#include "cgimap/json_formatter.hpp"
#include "cgimap/json_writer.hpp"
#include "cgimap/api06/changeset_download_handler.hpp"

#include <memory>
#include <string>
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>

namespace pt = boost::property_tree;

#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>
#include <catch2/catch_session.hpp>


class DatabaseTestsFixture
{
public:
  static void setTestDatabaseSchema(const std::filesystem::path& db_sql) {
    test_db_sql = db_sql;
  }

protected:
  DatabaseTestsFixture() = default;
  inline static std::filesystem::path test_db_sql{"test/structure.sql"};
  static test_database tdb;
};

test_database DatabaseTestsFixture::tdb{};

struct CGImapListener : Catch::EventListenerBase, DatabaseTestsFixture {

    using Catch::EventListenerBase::EventListenerBase; // inherit constructor

    void testRunStarting( Catch::TestRunInfo const& testRunInfo ) override {
      // load database schema when starting up tests
      tdb.setup(test_db_sql);
    }

    void testCaseStarting( Catch::TestCaseInfo const& testInfo ) override {
      tdb.testcase_starting();
    }

    void testCaseEnded( Catch::TestCaseStats const& testCaseStats ) override {
      tdb.testcase_ended();
    }
};

CATCH_REGISTER_LISTENER( CGImapListener )

std::string render_osmchange_json(data_selection &selection,
                                  void (data_selection::*writer)(output_formatter &),
                                  const std::string &generator = "test") {
  std::ostringstream output;
  std::ostringstream body;
  test_output_buffer buffer(output, body);
  json_formatter formatter(
      std::make_unique<json_writer>(buffer, false));

  formatter.start_document(generator, "osmChange");
  (selection.*writer)(formatter);
  formatter.end_document();
  formatter.flush();

  return body.str();
}

pt::ptree parse_json(const std::string &json) {
  pt::ptree tree;
  std::stringstream ss(json);
  pt::read_json(ss, tree);
  return tree;
}

TEST_CASE("JSON osmChange envelope formatter", "[osmchange][json][formatter]") {
  std::ostringstream output;
  std::ostringstream body;
  test_output_buffer buffer(output, body);
  auto formatter = std::make_unique<json_formatter>(
      std::make_unique<json_writer>(buffer, false));

  element_info node_info(1, 1, 123,
                    "2017-03-19T19:13:00Z", 1, std::string("user_1"), true);

  formatter->start_document("test", "osmChange");
  formatter->write_node(node_info, 9.0, 9.0,
                        tags_t{{"highway", "bus_stop"}});
  formatter->end_document();
  formatter->flush();

  pt::ptree tree = parse_json(body.str());
  REQUIRE(tree.get_optional<std::string>("copyright").has_value());
  REQUIRE(tree.get_optional<std::string>("attribution").has_value());
  REQUIRE(tree.get_optional<std::string>("license").has_value());
  const pt::ptree &nodes = tree.get_child("osmChange");
  REQUIRE(nodes.size() == 1);
  const pt::ptree &node = nodes.begin()->second;
  REQUIRE(node.get<std::string>("type") == "node");
  REQUIRE(node.get<int64_t>("version") == 1);
  REQUIRE(node.get<bool>("visible"));
  REQUIRE(node.get<std::string>("timestamp") == "2017-03-19T19:13:00Z");
  REQUIRE(node.get<std::string>("user") == "user_1");
  REQUIRE(node.get<int64_t>("uid") == 1);
  REQUIRE(node.get<std::string>("tags.highway") == "bus_stop");
}

TEST_CASE_METHOD( DatabaseTestsFixture, "test_changeset_select_node", "[changeset][selection][db]" ) {

  auto sel = tdb.get_data_selection();

  SECTION("Initialize test data") {

    tdb.run_sql(R"(
      INSERT INTO users (id, email, pass_crypt, creation_time, display_name, data_public)
      VALUES
        (1, 'user_1@example.com', '', '2017-03-19T19:13:00Z', 'user_1', true);

      INSERT INTO changesets (id, user_id, created_at, closed_at, num_changes)
      VALUES
        (1, 1, '2017-03-19T19:13:00Z', '2017-03-19T19:13:00Z', 1);

      INSERT INTO current_nodes (id, latitude, longitude, changeset_id, visible, "timestamp", tile, version)
      VALUES
        (1, 90000000, 90000000, 1, true,  '2017-03-19T19:13:00Z', 3229120632, 1);

      INSERT INTO nodes (node_id, latitude, longitude, changeset_id, visible,
                         "timestamp", tile, version, redaction_id)
      VALUES
        (1, 90000000, 90000000, 1, true,  '2017-03-19T19:13:00Z', 3229120632, 1, NULL);
      )");
  }

  SECTION("Selection checks") {

    int num = sel->select_historical_by_changesets({1});
    REQUIRE(num == 1); // should have selected one element from changeset 1

    test_formatter f;
    sel->write_nodes(f);
    REQUIRE(f.m_nodes.size() == 1); // should have written one node from changeset 1

    REQUIRE(
      test_formatter::node_t(
        element_info(1, 1, 1, "2017-03-19T19:13:00Z", 1, std::string("user_1"), true),
        9.0, 9.0,
        tags_t()) == f.m_nodes.front()); // node 1 in changeset 1
  }

  SECTION("JSON rendering checks") {
    REQUIRE(sel->select_historical_by_changesets({1}) == 1);
    const std::string json = render_osmchange_json(*sel, &data_selection::write_nodes);
    pt::ptree tree = parse_json(json);
    const auto nodes = tree.get_child("osmChange");
    REQUIRE(nodes.size() == 1);
    const pt::ptree &node = nodes.begin()->second;
    REQUIRE(node.get<std::string>("type") == "node");
    REQUIRE(node.get<int64_t>("id") == 1);
    REQUIRE(node.get<int64_t>("version") == 1);
    REQUIRE(node.get<int64_t>("changeset") == 1);
    REQUIRE(node.get<bool>("visible"));
    REQUIRE(node.get<double>("lat") == 9.0);
    REQUIRE(node.get<double>("lon") == 9.0);
    REQUIRE(node.get<std::string>("timestamp") == "2017-03-19T19:13:00Z");
  }
}

TEST_CASE_METHOD( DatabaseTestsFixture, "test_changeset_select_way", "[changeset][selection][db]" ) {

  auto sel = tdb.get_data_selection();

  SECTION("Initialize test data") {

  tdb.run_sql(R"(
    INSERT INTO users (id, email, pass_crypt, creation_time, display_name, data_public)
    VALUES
      (1, 'user_1@example.com', '', '2017-03-19T19:57:00Z', 'user_1', true);

    INSERT INTO changesets (id, user_id, created_at, closed_at, num_changes)
    VALUES
      (1, 1, '2017-03-19T19:13:00Z', '2017-03-19T19:57:00Z', 1),
      (2, 1, '2017-03-19T19:13:00Z', '2017-03-19T19:57:00Z', 2);

    INSERT INTO current_nodes (id, latitude, longitude, changeset_id, visible, "timestamp", tile, version)
    VALUES
      (1, 90000000, 90000000, 1, true,  '2017-03-19T19:57:00Z', 3229120632, 1);

    INSERT INTO nodes (node_id, latitude, longitude, changeset_id, visible,
                       "timestamp", tile, version, redaction_id)
    VALUES
      (1, 90000000, 90000000, 1, true,  '2017-03-19T19:57:00Z', 3229120632, 1, NULL);

    INSERT INTO ways (way_id, changeset_id, "timestamp", visible,
                      version, redaction_id)
    VALUES
      (1, 2, '2017-03-19T19:57:00Z', true, 2, NULL),
      (1, 2, '2017-03-19T19:57:00Z', true, 1, NULL);

    INSERT INTO way_nodes (way_id, version, node_id, sequence_id)
    VALUES
      (1, 2, 1, 1),
      (1, 1, 1, 1);
    )");
  }

  SECTION("Selection checks") {

    int num = sel->select_historical_by_changesets({2});
    REQUIRE(num == 2); // number of ways (2) selected from changeset 1

    test_formatter f;
    sel->write_ways(f);
    REQUIRE(f.m_ways.size() == 2); // number of ways (2) written from changeset 1

    REQUIRE(
        test_formatter::way_t(
        element_info(1, 1, 2, "2017-03-19T19:57:00Z", 1, std::string("user_1"), true),
        nodes_t{1},
        tags_t()) == f.m_ways[0]); // way 1, version 1 in changeset 1

    REQUIRE(
        test_formatter::way_t(
        element_info(1, 2, 2, "2017-03-19T19:57:00Z", 1, std::string("user_1"), true),
        nodes_t{1},
        tags_t()) == f.m_ways[1]); // way 1, version 2 in changeset 1
  }

  SECTION("JSON rendering checks") {
    REQUIRE(sel->select_historical_by_changesets({2}) == 2);
    const std::string json = render_osmchange_json(*sel, &data_selection::write_ways);
    pt::ptree tree = parse_json(json);
    const auto ways = tree.get_child("osmChange");
    REQUIRE(ways.size() == 2);
    const pt::ptree &way = ways.rbegin()->second;
    REQUIRE(way.get<std::string>("type") == "way");
    REQUIRE(way.get<int64_t>("id") == 1);
    REQUIRE(way.get<int64_t>("version") == 2);
    REQUIRE(way.get<int64_t>("changeset") == 2);
    REQUIRE(way.get<bool>("visible"));
    REQUIRE(way.get_child("nodes").size() == 1);
    REQUIRE(way.get_child("nodes").begin()->second.get_value<int64_t>() == 1);
  }
}

TEST_CASE_METHOD( DatabaseTestsFixture, "test_changeset_select_relation", "[changeset][selection][db]" ) {

  auto sel = tdb.get_data_selection();

  SECTION("Initialize test data") {

    tdb.run_sql(R"(
      INSERT INTO users (id, email, pass_crypt, creation_time, display_name, data_public)
      VALUES
        (1, 'user_1@example.com', '', '2017-03-19T20:15:00Z', 'user_1', true);

      INSERT INTO changesets (id, user_id, created_at, closed_at, num_changes)
      VALUES
        (1, 1, '2017-03-19T19:13:00Z', '2017-03-19T20:15:00Z', 1),
        (2, 1, '2017-03-19T19:13:00Z', '2017-03-19T20:15:00Z', 1);

      INSERT INTO current_nodes (id, latitude, longitude, changeset_id, visible, "timestamp", tile, version)
      VALUES
        (1, 90000000, 90000000, 1, true,  '2017-03-19T20:15:00Z', 3229120632, 1);

      INSERT INTO nodes (node_id, latitude, longitude, changeset_id, visible,
                         "timestamp", tile, version, redaction_id)
      VALUES
        (1, 90000000, 90000000, 1, true,  '2017-03-19T20:15:00Z', 3229120632, 1, NULL);

      INSERT INTO relations (relation_id, changeset_id, "timestamp",
                             visible, version, redaction_id)
      VALUES
        (1, 2, '2017-03-19T20:15:00Z', true, 1, NULL);

      INSERT INTO relation_members (relation_id, member_type, member_id,
                                    member_role, sequence_id, version)
      VALUES
        (1, 'Node', 1, 'foo', 1, 1);
      )");
  }

  SECTION("Selection checks") {

    int num = sel->select_historical_by_changesets({2});
    REQUIRE(num == 1); // number of relations (1) selected from changeset 1

    test_formatter f;
    sel->write_relations(f);
    REQUIRE(f.m_relations.size() == 1); // number of relations (1) written from changeset 1

    REQUIRE(
      test_formatter::relation_t(
        element_info(1, 1, 2, "2017-03-19T20:15:00Z", 1, std::string("user_1"), true),
        members_t{member_info(element_type::node, 1, "foo")},
        tags_t()) == f.m_relations.front());  // relation 1, version 1 in changeset 1
  }

  SECTION("JSON rendering checks") {
    REQUIRE(sel->select_historical_by_changesets({2}) == 1);
    const std::string json = render_osmchange_json(*sel, &data_selection::write_relations);
    pt::ptree tree = parse_json(json);
    const auto relations = tree.get_child("osmChange");
    REQUIRE(relations.size() == 1);
    const pt::ptree &relation = relations.begin()->second;
    REQUIRE(relation.get<std::string>("type") == "relation");
    REQUIRE(relation.get<int64_t>("id") == 1);
    REQUIRE(relation.get<int64_t>("version") == 1);
    REQUIRE(relation.get<int64_t>("changeset") == 2);
    REQUIRE(relation.get<bool>("visible"));
    const pt::ptree &members = relation.get_child("members");
    REQUIRE(members.size() == 1);
    const pt::ptree &member = members.begin()->second;
    REQUIRE(member.get<std::string>("type") == "node");
    REQUIRE(member.get<int64_t>("ref") == 1);
    REQUIRE(member.get<std::string>("role") == "foo");
  }
}

TEST_CASE_METHOD( DatabaseTestsFixture, "test_changeset_delete_json", "[changeset][json][db]" ) {

  auto sel = tdb.get_data_selection();

  tdb.run_sql(R"(
    INSERT INTO users (id, email, pass_crypt, creation_time, display_name, data_public)
    VALUES
      (1, 'user_1@example.com', '', '2017-03-19T20:20:00Z', 'user_1', true);

    INSERT INTO changesets (id, user_id, created_at, closed_at, num_changes)
    VALUES
      (1, 1, '2017-03-19T20:20:00Z', '2017-03-19T20:20:00Z', 1);

    INSERT INTO nodes (node_id, latitude, longitude, changeset_id, visible,
                       "timestamp", tile, version, redaction_id)
    VALUES
      (1, 90000000, 90000000, 1, false, '2017-03-19T20:20:00Z',
       3229120632, 2, NULL);

    INSERT INTO ways (way_id, changeset_id, "timestamp", visible,
                      version, redaction_id)
    VALUES
      (1, 1, '2017-03-19T20:20:00Z', false, 2, NULL);

    INSERT INTO relations (relation_id, changeset_id, "timestamp",
                           visible, version, redaction_id)
    VALUES
      (1, 1, '2017-03-19T20:20:00Z', false, 2, NULL);
  )");

  REQUIRE(sel->select_historical_by_changesets({1}) == 3);

  const std::string json = render_osmchange_json(*sel, &data_selection::write_nodes);
  pt::ptree node_tree = parse_json(json);
  const pt::ptree &deleted_node = node_tree.get_child("osmChange").begin()->second;
  REQUIRE(deleted_node.get<std::string>("type") == "node");
  REQUIRE(deleted_node.get<int64_t>("id") == 1);
  REQUIRE(deleted_node.get<int64_t>("version") == 2);
  REQUIRE(deleted_node.get<int64_t>("changeset") == 1);
  REQUIRE_FALSE(deleted_node.get<bool>("visible"));
  REQUIRE_FALSE(deleted_node.get_optional<double>("lat").has_value());
  REQUIRE_FALSE(deleted_node.get_optional<double>("lon").has_value());

  const std::string way_json =
      render_osmchange_json(*sel, &data_selection::write_ways);
  pt::ptree way_tree = parse_json(way_json);
  const pt::ptree &deleted_way = way_tree.get_child("osmChange").begin()->second;
  REQUIRE(deleted_way.get<std::string>("type") == "way");
  REQUIRE(deleted_way.get<int64_t>("id") == 1);
  REQUIRE(deleted_way.get<int64_t>("version") == 2);
  REQUIRE_FALSE(deleted_way.get<bool>("visible"));
  REQUIRE_FALSE(deleted_way.get_child_optional("nodes").has_value());

  const std::string relation_json =
      render_osmchange_json(*sel, &data_selection::write_relations);
  pt::ptree relation_tree = parse_json(relation_json);
  const pt::ptree &deleted_relation =
      relation_tree.get_child("osmChange").begin()->second;
  REQUIRE(deleted_relation.get<std::string>("type") == "relation");
  REQUIRE(deleted_relation.get<int64_t>("id") == 1);
  REQUIRE(deleted_relation.get<int64_t>("version") == 2);
  REQUIRE_FALSE(deleted_relation.get<bool>("visible"));
  REQUIRE_FALSE(deleted_relation.get_child_optional("members").has_value());
}

TEST_CASE_METHOD( DatabaseTestsFixture, "test_changeset_redacted", "[changeset][selection][json][db]" ) {

  auto sel = tdb.get_data_selection();

  SECTION("Initialize test data") {

    tdb.run_sql(R"(
      INSERT INTO users (id, email, pass_crypt, creation_time, display_name, data_public)
      VALUES
        (1, 'user_1@example.com', '', '2017-03-19T20:18:00Z', 'user_1', true);

      INSERT INTO changesets (id, user_id, created_at, closed_at, num_changes)
      VALUES
        (1, 1, '2017-03-19T20:18:00Z', '2017-03-19T20:18:00Z', 1),
        (2, 1, '2017-03-19T20:18:00Z', '2017-03-19T20:18:00Z', 1),
        (3, 1, '2017-03-19T20:18:00Z', '2017-03-19T20:18:00Z', 1);

      INSERT INTO redactions (id, title, description, created_at, updated_at, user_id)
      VALUES
        (1, 'test redaction', 'test redaction description', '2017-03-19T20:18:00Z', '2017-03-19T20:18:00Z', 1);

      INSERT INTO current_nodes (id, latitude, longitude, changeset_id, visible, "timestamp", tile, version)
      VALUES
        (1, 0, 0, 3, true,  '2017-03-19T20:18:00Z', 3221225472, 3);

      INSERT INTO nodes (node_id, latitude, longitude, changeset_id, visible,
                         "timestamp", tile, version, redaction_id)
      VALUES
        (1, 0, 0, 1, true,  '2017-03-19T20:18:00Z', 3221225472, 1, NULL),
        (1, 0, 0, 2, true,  '2017-03-19T20:18:00Z', 3221225472, 2, 1),
        (1, 0, 0, 3, true,  '2017-03-19T20:18:00Z', 3221225472, 3, NULL);
      )");
  }

  SECTION("Regular user selection and JSON checks") {

    {
      int num = sel->select_historical_by_changesets({2});
      REQUIRE(num == 0); // number of elements (0) selected by regular user from changeset 2

      test_formatter f;
      sel->write_nodes(f);
      REQUIRE(f.m_nodes.empty()); // number of nodes (0) written for regular user from changeset 2

      const std::string json =
          render_osmchange_json(*sel, &data_selection::write_nodes);
      pt::ptree tree = parse_json(json);
      REQUIRE(tree.get_child("osmChange").empty());
    }

  }

  SECTION("Moderator selection and JSON checks") {
    // as a moderator, should have all redacted elements shown.
    sel->set_redactions_visible(true);
    {
      int num = sel->select_historical_by_changesets({2});
      REQUIRE(num ==  1);  // number of elements (1) selected by moderator from changeset 2

      test_formatter f;
      sel->write_nodes(f);
      REQUIRE(f.m_nodes.size() == 1); // number of nodes (1) written for moderator from changeset 2

      REQUIRE(
        test_formatter::node_t(
          element_info(1, 2, 2, "2017-03-19T20:18:00Z", 1, std::string("user_1"), true),
          0.0, 0.0,
          tags_t()) == f.m_nodes.front()); // redacted node 1 in changeset 2

      const std::string json =
          render_osmchange_json(*sel, &data_selection::write_nodes);
      pt::ptree tree = parse_json(json);
      const pt::ptree &nodes = tree.get_child("osmChange");
      REQUIRE(nodes.size() == 1);
      const pt::ptree &node = nodes.begin()->second;
      REQUIRE(node.get<std::string>("type") == "node");
      REQUIRE(node.get<int64_t>("id") == 1);
      REQUIRE(node.get<int64_t>("version") == 2);
      REQUIRE(node.get<int64_t>("changeset") == 2);
      REQUIRE(node.get<bool>("visible"));
    }
  }
}

int main(int argc, char *argv[]) {
  Catch::Session session;

  std::filesystem::path test_db_sql{ "test/structure.sql" };

  using namespace Catch::Clara;
  auto cli =
      session.cli()
      | Opt(test_db_sql,
            "db-schema")    // bind variable to a new option, with a hint string
            ["--db-schema"] // the option names it will respond to
      ("test database schema file"); // description string for the help output

  session.cli(cli);

  if (int returnCode = session.applyCommandLine(argc, argv); returnCode != 0)
    return returnCode;

  if (!test_db_sql.empty())
    DatabaseTestsFixture::setTestDatabaseSchema(test_db_sql);

  return session.run();
}


