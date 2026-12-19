#ifndef NTRP_COMPLEXITY_PERFALG_H
#define NTRP_COMPLEXITY_PERFALG_H

/**
 * @file PerfAlg.h Declaration of PerfAlg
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

#include "complexity/PerfRegistry.h"

#include <boost/shared_ptr.hpp>
#include <limits>
#include <string>
#include <utility>

namespace complexity {

template <typename EQN, typename T>
class PerfAlg : public T {
 public:
  template <typename... Args>
  PerfAlg(boost::shared_ptr<PerfRegistry> registry, const char* name,
          Args&&... args)
      : T(std::forward<Args>(args)...),
        registry_(std::move(registry)),
        name_(name) {
    if (registry_) {
      registry_->template registerAlg<EQN>(name_);
    }
  }

  const std::string& getName() const { return name_; }

  double predicted(double size, int nTimes) const {
    return registry_ ? registry_->predicted(name_, size, nTimes)
                     : std::numeric_limits<double>::quiet_NaN();
  }

 private:
  boost::shared_ptr<PerfRegistry> registry_;
  std::string name_;
};  // class PerfAlg

}  // namespace complexity

#endif  // NTRP_COMPLEXITY_PERFALG_H
