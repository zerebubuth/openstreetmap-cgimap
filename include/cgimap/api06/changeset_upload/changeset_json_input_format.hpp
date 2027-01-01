/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2026 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#ifndef CHANGESET_JSON_INPUT_FORMAT_HPP
#define CHANGESET_JSON_INPUT_FORMAT_HPP

#include "cgimap/api06/changeset_upload/osmobject.hpp"
#include "cgimap/util.hpp"

#include "sjparser/sjparser.h"

#include <functional>
#include <map>
#include <string>

namespace api06 {

class ChangesetJSONParser {
public:
  std::map<std::string, std::string> process_message(const std::string &data) {
    m_tags.clear();

    try {
      m_parser.parse(data);
      m_parser.finish();

      if (m_parser.parser().isEmpty()) {
        throw payload_error("Invalid JSON payload");
      }

      return m_tags;
    } catch (const std::exception &e) {
      throw http::bad_request(e.what());
    }
  }

private:
  static constexpr size_t max_tag_length = 255;

  class ChangesetTagsParser
      : public SJParser::SMap<SJParser::Value<std::string>> {
  public:
    using Base = SJParser::SMap<SJParser::Value<std::string>>;

    explicit ChangesetTagsParser(Base::ElementCallback callback)
        : Base{SJParser::Value<std::string>{}, std::move(callback)} {}

    ChangesetTagsParser(ChangesetTagsParser &&other) noexcept
        : Base{std::move(other)} {}
    ChangesetTagsParser(const ChangesetTagsParser &) = delete;
    ChangesetTagsParser &operator=(const ChangesetTagsParser &) = delete;
    ChangesetTagsParser &operator=(ChangesetTagsParser &&) = delete;
    ~ChangesetTagsParser() override = default;

    void on(SJParser::NullT) override {
      throw payload_error("changeset tags must be an object");
    }
  };

  class ChangesetObjectParser
      : public SJParser::Object<ChangesetTagsParser> {
  public:
    using Base = SJParser::Object<ChangesetTagsParser>;

    explicit ChangesetObjectParser(
        ChangesetTagsParser::ElementCallback callback)
        : Base{std::tuple{
                   SJParser::Member{"tags",
                                    ChangesetTagsParser{std::move(callback)},
                                    SJParser::Presence::Optional}},
               SJParser::ObjectOptions{SJParser::Reaction::Ignore}} {}

    ChangesetObjectParser(ChangesetObjectParser &&other) noexcept
        : Base{std::move(other)} {}
    ChangesetObjectParser(const ChangesetObjectParser &) = delete;
    ChangesetObjectParser &operator=(const ChangesetObjectParser &) = delete;
    ChangesetObjectParser &operator=(ChangesetObjectParser &&) = delete;
    ~ChangesetObjectParser() override = default;

    void on(SJParser::MapStartT /*value*/) override {
      reset();
      setNotEmpty();
    }

    void on(SJParser::NullT) override {
      throw payload_error("changeset must be an object");
    }
  };

  using MainParser = decltype(SJParser::Parser{
      SJParser::Object{
          std::tuple{
              SJParser::Member{"changeset",
                               ChangesetObjectParser{nullptr}}},
          SJParser::ObjectOptions{SJParser::Reaction::Ignore}}});

  bool process_tag(const std::string &key,
                   SJParser::Value<std::string> &value_parser) {
    const std::string &value = value_parser.get();

    if (key.empty()) {
      throw payload_error("Key may not be empty");
    }
    if (unicode_strlen(key) > max_tag_length) {
      throw payload_error("Key has more than 255 unicode characters");
    }
    if (unicode_strlen(value) > max_tag_length) {
      throw payload_error("Value has more than 255 unicode characters");
    }

    m_tags[key] = value;
    return true;
  }

  MainParser m_parser{SJParser::Parser{
      SJParser::Object{
          std::tuple{
              SJParser::Member{
                  "changeset",
                  ChangesetObjectParser{
                      std::bind_front(&ChangesetJSONParser::process_tag, this)}}},
          SJParser::ObjectOptions{SJParser::Reaction::Ignore}}}};

  std::map<std::string, std::string> m_tags;
};

} // namespace api06

#endif // CHANGESET_JSON_INPUT_FORMAT_HPP
