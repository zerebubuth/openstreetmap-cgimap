/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#ifndef ROUTER_HPP
#define ROUTER_HPP

#include "cgimap/types.hpp"

#include <string_view>
#include <tuple>
#include <utility>
#include <vector>


template<typename ... input_t>
using tuple_cat_t = decltype(std::tuple_cat(std::declval<input_t>()...));

// iterates over the split up parts of the item being matched.
using part_iterator = std::vector<std::string_view>::const_iterator;

/* predeclarations of the AST classes which can be matched. since an
 * expression is used to build up the match, many of these have to refer
 * to each other.
 *
 * the AST classes all have a type match_type which indicates the tuple
 * they return if they do not throw a match error. also, each have a
 * match() method which checks whether the AST parses correctly and
 * returns the full type indicated by match_type.
 */
struct match_string;
struct match_osm_id;
struct match_begin;

template <typename LeftType, typename RightType> struct match_and;

/**
 * utility class included to map the necessary operators to form the match
 * expression to the construction of the AST objects. the reason these are
 * explicitly declared, rather than templated, is to allow the compiler to
 * correctly generate implicit constructors. this makes it much more
 * readable (e.g: "foo"/"bar" rather than match_string("foo") /
 * match_string("bar")).
 */
template <typename Self> struct ops {
  match_and<Self, match_string> operator/(const match_string &rhs) const noexcept {
    return match_and<Self, match_string>(*static_cast<const Self *>(this), rhs);
  }
  match_and<Self, match_osm_id> operator/(const match_osm_id &rhs) const noexcept {
    return match_and<Self, match_osm_id>(*static_cast<const Self *>(this), rhs);
  }
};

/**
 * effectively a cons cell for sequencing matches.
 */
template <typename LeftType, typename RightType>
struct match_and : public ops<match_and<LeftType, RightType> > {

  using match_type = tuple_cat_t<typename LeftType::match_type, typename RightType::match_type>;

  using fragment_count = std::integral_constant<std::size_t,
      LeftType::fragment_count::value + RightType::fragment_count::value>;

  match_and(const LeftType &l, const RightType &r) : lhs(l), rhs(r) {}

  std::pair<match_type, bool> match(part_iterator &begin, const part_iterator &end) const noexcept {
    auto [ lval, lerror ] = lhs.match(begin, end);
    if (lerror)
      return {match_type(), true};
    auto [ rval, rerror ] = rhs.match(begin, end);
    if (rerror)
      return {match_type(), true};
    return {std::tuple_cat(lval, rval), false};
  }

private:
  LeftType lhs;
  RightType rhs;
};

/**
 * matches a literal string, passed in the constructor.
 */
struct match_string : public ops<match_string> {
  // doesn't return anything, simply fails if the string doesn't match.
  using match_type = std::tuple<>;
  using fragment_count = std::integral_constant<std::size_t, 1>;

  // implicit constructor intended, so that the use of this class is
  // hidden and easier / nicer to read.
  template <typename T>
  requires std::is_convertible_v<T, std::string_view>
  match_string(T&& s) : str(std::forward<T>(s)) {}

  std::pair<match_type, bool> match(part_iterator &begin, const part_iterator &end) const noexcept;
private:
  std::string_view str;
};

/**
 * match an OSM ID, returning it in the match tuple.
 */
struct match_osm_id : public ops<match_osm_id> {
  using match_type = std::tuple<osm_nwr_id_t>;
  using fragment_count = std::integral_constant<std::size_t, 1>;
  match_osm_id() = default;
  std::pair<match_type, bool> match(part_iterator &begin, const part_iterator &end) const noexcept;
};

/**
 * null match - it'll match anything. it's only here to anchor the expression
 * with the correct type, allowing us to write the rest of the expression
 * without needing explicit constructors for the string literal matches.
 */
struct match_begin : public ops<match_begin> {
  using match_type = std::tuple<>;
  using fragment_count = std::integral_constant<std::size_t, 0>; // not an actual content matcher
  match_begin() = default;
  [[nodiscard]] inline std::pair<match_type, bool> match(const part_iterator&, const part_iterator&) const noexcept{
    return {match_type(), false};
  }
};

namespace match {
// match items, given nicer names so that expressions are easier to read.
  static constexpr match_begin root;
  static constexpr match_osm_id osm_id;
}


#endif /* ROUTER_HPP */
