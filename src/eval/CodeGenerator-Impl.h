#ifndef NTRP_EVAL_CODEGENERATOR_H
#error Do not include this file. This is used internaly by CodeGenerator.h
#endif

/**
 * @file CodeGenerator-Impl.h Implementation of eval::CodeGenerator
 */

#include "eval/util/InstructionPrinter.h"
#include "util/log.h"

#include <boost/log/attributes/named_scope.hpp>

namespace eval {

namespace detail {

template <typename F>
struct SumOpTraits {
  static constexpr const char* kName = "Sum";
  static F identity() { return F(0); }
  static bool isIdentity(const F& v) { return v.template is<0>(); }
  static void combineConst(F& acc, bool isPos, const F& rhs) {
    acc += isPos ? rhs : -rhs;
  }
  static eval::InstructionEnum binaryOp(bool isPos) {
    return isPos ? eval::InstructionEnum::ADD : eval::InstructionEnum::SUB;
  }
  static eval::InstructionEnum inPlaceOp(bool isPos) {
    return isPos ? eval::InstructionEnum::ADDTO
                 : eval::InstructionEnum::SUBFROM;
  }
  static eval::InstructionEnum constOp() { return eval::InstructionEnum::ADDC; }
};

template <typename F>
struct ProductOpTraits {
  static constexpr const char* kName = "Product";
  static F identity() { return F(1); }
  static bool isIdentity(const F& v) { return v.template is<1>(); }
  static void combineConst(F& acc, bool isPos, const F& rhs) {
    acc *= isPos ? rhs : rhs.getInverse();
  }
  static eval::InstructionEnum binaryOp(bool isPos) {
    return isPos ? eval::InstructionEnum::MUL : eval::InstructionEnum::DIV;
  }
  static eval::InstructionEnum inPlaceOp(bool isPos) {
    return isPos ? eval::InstructionEnum::MULBY : eval::InstructionEnum::DIVBY;
  }
  static eval::InstructionEnum constOp() { return eval::InstructionEnum::MULC; }
};

}  // namespace detail

template <typename F>
template <typename OpTraits, typename NodeList>
void CodeGenerator<F>::processChain(const NodeList& v) {
  const int nTerms = v.getNumberOfNodes();
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for " << OpTraits::kName << " " << nTerms
        << " terms...";
  int accLocation = -1;        // Location where combined chain is stored
  int firstTermLocation = -1;  // Location of first non-constant term
  F constAcc = OpTraits::identity();

  for (int i = 0; i < nTerms; ++i) {
    v.getNode(i).accept(*this);
    if (resultLocation_ < 0) {
      OpTraits::combineConst(constAcc, v.isPos(i), this->resultValue_);
      continue;
    }
    if (accLocation < 0) {
      if (firstTermLocation >= 0) {
        if (this->alloc.isTemporaryLocation(firstTermLocation)) {
          accLocation = firstTermLocation;
        } else {
          accLocation = reserveAnnotatedTemp();
          codePtr_->push_back(eval::Instruction<F>(
              OpTraits::binaryOp(v.isPos(i)), firstTermLocation,
              this->resultLocation_, accLocation));
          LDBG_ << codePtr_->back();
          continue;
        }
      } else {
        firstTermLocation = this->resultLocation_;
        continue;
      }
    }
    if (i < nTerms - 1) {
      codePtr_->push_back(eval::Instruction<F>(
          OpTraits::inPlaceOp(v.isPos(i)), this->resultLocation_, 0,
          accLocation));
    } else {
      codePtr_->push_back(eval::Instruction<F>(OpTraits::binaryOp(v.isPos(i)),
                                               accLocation,
                                               this->resultLocation_,
                                               accLocation));
    }
    LDBG_ << codePtr_->back();
    if (this->alloc.isTemporaryLocation(this->resultLocation_)) {
      this->alloc.releaseLocation(this->resultLocation_);
    }
  }

  // Three outcomes after scanning all terms:
  //  1. Only constants seen (accLocation < 0 && firstTermLocation < 0).
  //  2. Single non-constant term with optional accumulated constant.
  //  3. Multiple non-constant terms accumulated into accLocation.
  if (accLocation < 0) {
    if (firstTermLocation < 0) {
      this->resultValue_ = constAcc;
      this->resultLocation_ = -1;
    } else {
      if (!OpTraits::isIdentity(constAcc)) {
        accLocation = this->alloc.isTemporaryLocation(firstTermLocation)
                          ? firstTermLocation
                          : reserveAnnotatedTemp();
        codePtr_->push_back(eval::Instruction<F>(
            OpTraits::constOp(), firstTermLocation, constAcc, accLocation));
        LDBG_ << codePtr_->back();
      } else {
        accLocation = firstTermLocation;
      }
      this->resultLocation_ = accLocation;
    }
  } else {
    if (!OpTraits::isIdentity(constAcc)) {
      codePtr_->push_back(eval::Instruction<F>(OpTraits::constOp(), accLocation,
                                               constAcc, accLocation));
      LDBG_ << codePtr_->back();
    }
    resultLocation_ = accLocation;
  }
}

template <typename F>
void CodeGenerator<F>::process(const context::Sum& v) {
  processChain<detail::SumOpTraits<F> >(v);
}

template <typename F>
void CodeGenerator<F>::process(const context::Product& v) {
  processChain<detail::ProductOpTraits<F> >(v);
}

template <typename F>
void CodeGenerator<F>::process(const context::Assignment& v) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Assignment to '" << v.getId() << "' ("
        << cntxPtr_->getIdIndex(v.getId()) << ")";

  v.getValue().accept(*this);  // Process right hand side first.

  // Get last instruction produced by rhs.
  if (!codePtr_ || (codePtr_->size() == 0)) {
    const char* err =
        "Unexpected null or empty code array while generating code for "
        "assignment";
    LERR_ << err;
    throw std::runtime_error(err);
  }
  // Get index of a variable to assign to.
  int idxDest = this->cntxPtr_->getIdIndex(v.getId());
  if (resultLocation_ < 0) {  // Result is just a constant.
    codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::SET, 0,
                                             resultValue_, idxDest));
  } else if (!this->alloc.isTemporaryLocation(resultLocation_)) {
    codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::COPY,
                                             resultLocation_, 0, idxDest));
  } else {  // Temporary location, modify last instruction
    eval::Instruction<F>& last = codePtr_->back();
    last.setDestination(idxDest);
    annPtr_->setDataName(idxDest, v.getId());
  }
}

template <typename F>
void CodeGenerator<F>::process(const context::Determinant& v) {
  const context::Matrix& mtx = v.getMatrix();

  int nRows = mtx.getNRows();
  int nCols = mtx.getNCols();

  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Determinant of matrix " << mtx.getName() << " "
        << nRows << "x" << nCols;

  int matrixStart = this->alloc.reserveLocation(
      nRows * nCols, false /* non-temporary */);

  codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::SETM,
                                           nRows * nCols, F(0), matrixStart));
  LDBG_ << this->codePtr_->back();

  for (int i = 0; i < nRows; i++) {
    for (int j = 0; j < nCols; j++) {
      int loc = matrixStart + i * nRows + j;

      const context::Value& val = mtx.getEntry(i, j);

      std::ostringstream ss;
      ss << "(" << i << "," << j << ") = ";
      context::Printer strPrinter(ss);
      val.accept(strPrinter);
      int startInstr = this->codePtr_->size();

      val.accept(*this);

      if (resultLocation_ < 0) {
        if (!this->resultValue_.template is<0>()) {
          this->annPtr_->addAnnotation(startInstr, ss.str());
          codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::SET,
                                                   1, this->resultValue_, loc));
          LDBG_ << this->codePtr_->back();
        }
      } else {
        this->annPtr_->addAnnotation(startInstr, ss.str());
        if (!this->alloc.isTemporaryLocation(resultLocation_)) {
          codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::COPY,
                                                   resultLocation_, 0, loc));
          LDBG_ << this->codePtr_->back();
        } else {
          this->setLastDestination(loc);
        }
      }
      std::stringstream oss;
      oss << mtx.getName() << "(" << i << "," << j << ")";
      annPtr_->setDataName(loc, oss.str());
    }
  }

  int loc = reserveAnnotatedTemp();
  codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::DET,
                                           matrixStart, nRows, loc));
  LDBG_ << this->codePtr_->back();
  resultLocation_ = loc;
}

template <typename F>
void CodeGenerator<F>::process(const context::Function& f) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Function: " << f.getName().toString();
  switch (f.getName().getId()) {
    case context::FunctionEnum::DET: {
    } break;
    default:
      LERR_ << "Unimplemented function";
  }
}

template <typename F>
void CodeGenerator<F>::process(const context::Id& v) {
  int varIndex = cntxPtr_->getIdIndex(v.getName());
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Id '" << v.getName() << "' (" << varIndex
        << ")";

  this->resultLocation_ = varIndex;
}

template <typename F>
void CodeGenerator<F>::process(const context::Integer& v) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Integer '" << v.getInt() << "'";

  // Convert integer represented as string into Field value so arbitrarily
  // large integer literals are supported up to the field modulus.
  const std::string& val = v.getInt();

  this->resultValue_.template setTo<0>();
  const F radix(10);
  for (size_t i = 0; i < val.size(); ++i) {
    this->resultValue_ *= radix;
    this->resultValue_ += F(val[i] - '0');
  }
  this->resultLocation_ = -1;
}

template <typename F>
void CodeGenerator<F>::process(const context::Matrix& /* v */) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Matrix...";
  throw std::logic_error("Cant generate code for Matrix");
}

template <typename F>
void CodeGenerator<F>::process(const context::NamedValue&) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for NamedValue...";
  throw std::logic_error("Cant generate code for NamedValue");
}

template <typename F>
void CodeGenerator<F>::process(const context::Negation& v) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Negation...";
  v.getValue().accept(*this);
  if (this->resultLocation_ < 0) {
    this->resultLocation_ = -1;
    this->resultValue_.negate();
  } else {
    int loc = reserveAnnotatedTemp();
    this->codePtr_->push_back(eval::Instruction<F>(
        eval::InstructionEnum::NEG, this->resultLocation_, 0, loc));
    LDBG_ << this->codePtr_->back();
    this->resultLocation_ = loc;
  }
}

template <typename F>
void CodeGenerator<F>::process(const context::Power& v) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Power...";
  v.getLeftValue().accept(*this);
  long exponent = v.getExponent();
  if (this->resultLocation_ < 0) {
    this->resultLocation_ = -1;
    F val = this->resultValue_;
    for (int i = 0; i < exponent; i++) {
      this->resultValue_ *= val;
    }
  } else {
    int loc = reserveAnnotatedTemp();
    codePtr_->push_back(eval::Instruction<F>(eval::InstructionEnum::POW,
                                             resultLocation_, exponent, loc));
    LDBG_ << this->codePtr_->back();
    this->resultLocation_ = loc;
  }
}

template <typename F>
void CodeGenerator<F>::process(const context::RealNumber&) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for RealNumber...";
  throw std::logic_error("Cant generate code for Real Number");
}

template <typename F>
void CodeGenerator<F>::process(const context::String&) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for String...";
  throw std::logic_error("Cant generate code for String");
}

template <typename F>
void CodeGenerator<F>::process(const context::Table&) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for Table...";
  LERR_ << "Cant generate code for table";
  throw std::logic_error("Cant generate code for table");
}

template <typename F>
void CodeGenerator<F>::process(const context::ValueList& /* v */) {
  BOOST_LOG_FUNCTION();
  LTRC_ << "Generating code for ValueList...";
  LERR_ << "Cant generate code for Value list";
  throw std::logic_error("Cant generate code for Value list");
}

}  // namespace eval
