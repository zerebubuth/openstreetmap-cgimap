/**
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * This file is part of openstreetmap-cgimap (https://github.com/zerebubuth/openstreetmap-cgimap/).
 *
 * Copyright (C) 2009-2025 by the openstreetmap-cgimap developer community.
 * For a full list of authors see the git log.
 */

#include "cgimap/backend/apidb/transaction_manager.hpp"

#include <algorithm>
#include <string>
#include <pqxx/pqxx>

Transaction_Owner_ReadOnly::Transaction_Owner_ReadOnly(pqxx::connection &conn,
    std::vector<std::string_view> &prep_stmt) :
    m_txn { conn }, m_prep_stmt { prep_stmt }
{
}

pqxx::transaction_base& Transaction_Owner_ReadOnly::get_transaction()
{
  return m_txn;
}

std::vector<std::string_view>& Transaction_Owner_ReadOnly::get_prep_stmt()
{
  return m_prep_stmt;
}

Transaction_Owner_ReadWrite::Transaction_Owner_ReadWrite(pqxx::connection &conn,
    std::vector<std::string_view> &prep_stmt) :
    m_txn { conn }, m_prep_stmt { prep_stmt }
{
}

pqxx::transaction_base& Transaction_Owner_ReadWrite::get_transaction()
{
  return m_txn;
}

std::vector<std::string_view>& Transaction_Owner_ReadWrite::get_prep_stmt()
{
  return m_prep_stmt;
}

Transaction_Manager::Transaction_Manager(Transaction_Owner_Base &to) :
    m_txn { to.get_transaction() }, m_prep_stmt(to.get_prep_stmt())
{
}

void Transaction_Manager::prepare(std::string_view name,
                                  const char* statement) {
  if (std::ranges::find(m_prep_stmt, name) == m_prep_stmt.end())
  {
    const std::string prepared_name{name};
    m_txn.conn().prepare(prepared_name, statement);
    m_prep_stmt.push_back(name);
  }
}

pqxx::result Transaction_Manager::exec(std::string_view query) {
#if PQXX_LIBRARY_VERSION_COMPARE(PQXX_VERSION_MAJOR, PQXX_VERSION_MINOR, PQXX_VERSION_PATCH, 7, 10, 0)
  return m_txn.exec(std::string{query});
#else
  return m_txn.exec(query);
#endif
}

