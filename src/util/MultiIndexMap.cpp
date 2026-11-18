/**
 * @file MultiIndexMap.cpp Implementation of MultiIndexMap class
 *
 * Copyright (C) 2010  Arthur D. Cherba
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "MultiIndexMap.h"

#include <ostream>
#include <sstream>
#include <string>

namespace util {

MultiIndexMap MultiIndexMap::error_;

const MultiIndexMap& MultiIndexMap::operator[](const std::string& idx) const {
  if (value_.which() == MultiIndexMap::MAP) {
    const MultiIndexMap::Mim& mim = boost::get<Mim>(this->value_);
    Mim::const_iterator it = mim.find(idx);
    if (it == mim.end()) return error_ = MultiIndexMap();
    return it->second;
  }
  return error_ = MultiIndexMap();
}

const MultiIndexMap& MultiIndexMap::operator[](int idx) const {
  if (value_.which() == MultiIndexMap::LIST) {
    const MultiIndexMap::Mil& mil = boost::get<Mil>(this->value_);
    Mil::const_iterator it = mil.find(idx);
    if (it == mil.end()) return error_ = MultiIndexMap();
    return it->second;
  }
  return error_ = MultiIndexMap();
}

MultiIndexMap& MultiIndexMap::operator[](const std::string& idx) {
  if (value_.which() != MultiIndexMap::MAP) {
    this->value_ = MultiIndexMap::Mim();
  }
  MultiIndexMap::Mim& mim = boost::get<Mim>(this->value_);
  return mim[idx];
}

MultiIndexMap& MultiIndexMap::operator[](int idx) {
  if (value_.which() != MultiIndexMap::LIST) {
    this->value_ = MultiIndexMap::Mil();
  }
  MultiIndexMap::Mil& mil = boost::get<Mil>(this->value_);
  return mil[idx];
}

MultiIndexMap& MultiIndexMap::operator+=(const std::string& val) {
  if (value_.which() != MultiIndexMap::LIST) {
    this->value_ = MultiIndexMap::Mil();
  }
  MultiIndexMap::Mil& mil = boost::get<Mil>(this->value_);
  mil[mil.size()] = val;
  return *this;
}

MultiIndexMap& MultiIndexMap::operator+=(const MultiIndexMap& val) {
  if (value_.which() != MultiIndexMap::LIST) {
    this->value_ = MultiIndexMap::Mil();
  }
  MultiIndexMap::Mil& mil = boost::get<Mil>(this->value_);
  mil[mil.size()] = val;
  return *this;
}

bool MultiIndexMap::empty() const {
  switch (value_.which()) {
    case STRING:
      return boost::get<std::string>(value_).empty();
    case LIST:
      return boost::get<Mil>(value_).empty();
    case MAP:
      return boost::get<Mim>(value_).empty();
    default:
      return true;
  }
}

YAML::Node MultiIndexMap::toYaml() const {
  switch (value_.which()) {
    case STRING: {
      const std::string& str = boost::get<std::string>(value_);
      if (str.empty()) {
        return YAML::Node();
      }
      return YAML::Node(str);
    }
    case LIST: {
      const Mil& list = boost::get<Mil>(value_);
      YAML::Node node(YAML::NodeType::Sequence);
      for (Mil::const_iterator it = list.begin(); it != list.end(); ++it) {
        node.push_back(it->second.toYaml());
      }
      return node;
    }
    case MAP: {
      const Mim& map = boost::get<Mim>(value_);
      YAML::Node node(YAML::NodeType::Map);
      for (Mim::const_iterator it = map.begin(); it != map.end(); ++it) {
        node[it->first] = it->second.toYaml();
      }
      return node;
    }
    default:
      return YAML::Node();
  }
}

std::ostream& operator<<(std::ostream& os, const MultiIndexMap& val) {
  if (val.empty()) {
    return os;
  }
  YAML::Node node = val.toYaml();
  if (node.IsDefined() && !node.IsNull()) {
    os << node;
  }
  return os;
}

}  // namespace util

namespace YAML {

bool convert<util::MultiIndexMap>::decode(const Node& node,
                                          util::MultiIndexMap& rhs) {
  if (node.IsScalar()) {
    rhs = node.as<std::string>();
    return true;
  } else if (node.IsSequence()) {
    for (std::size_t i = 0; i < node.size(); ++i) {
      util::MultiIndexMap item;
      convert<util::MultiIndexMap>::decode(node[i], item);
      rhs += item;
    }
    return true;
  } else if (node.IsMap()) {
    for (const_iterator it = node.begin(); it != node.end(); ++it) {
      util::MultiIndexMap item;
      convert<util::MultiIndexMap>::decode(it->second, item);
      rhs[it->first.as<std::string>()] = item;
    }
    return true;
  }
  return false;
}

}  // namespace YAML
