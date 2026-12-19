#ifndef NTRP_RUN_INTERPOLATION_H_
#define NTRP_RUN_INTERPOLATION_H_

/**
 * @file Interpolation.h Given interpolation profile instantiates
 *       and runs interpolator
 */

#include "complexity/AlgEnum.h"
#include "complexity/PerfRegistry.h"
#include "eval/CodeGenerator.h"
#include "eval/util/InstructionCounter.h"
#include "interp/Interpolator.h"
#include "interp/VandSolveTypeEnum.h"
#include "math/util/random.h"
#include "operation/eval/benchmark.h"
#include "operation/vandermonde/benchmark.h"
#include "runprofile/InterpProfile.h"
#include "util/MultiIndexMap.h"

#include <boost/shared_ptr.hpp>
#include <ctime>  // std::time
#include <fstream>
#include <iomanip>

#define LOG_MODULE ::logging::LogModuleEnum::RUN

namespace run {

/**
 * @brief Instantiate templeted interpolation structures for particualar field
 *        specified by interpolation profile, and start interpolation process,
 *        for a given black box specified as syntax tree (InterpContext)
 *        During execution InterpContext is compiled into bytecode.
 *        Instantiation over different field is split in separate compilation
 * units, this somewhat reduces compilation error messages since they do not
 * repeat for each instantiation
 */
class Interpolation {
  boost::shared_ptr<runprofile::InterpProfile const> interpProfile_;

 public:
  Interpolation(
      const boost::shared_ptr<runprofile::InterpProfile const>& interpProfile)
      : interpProfile_(interpProfile){};
#ifdef FIELD_DYNAMIC32
  int runDynamic32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
                   util::MultiIndexMap* m);
#endif
#ifdef FIELD_A32
  int runA32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_B32
  int runB32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_C32
  int runC32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_P31
  int runP31(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_P30
  int runP30(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_AB32
  int runAB32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_BC32
  int runBC32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_AC32
  int runAC32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_CRT32
  int runCRT32(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
               util::MultiIndexMap* m);
#endif
#ifdef FIELD_DYNAMIC64
  int runDynamic64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
                   util::MultiIndexMap* m);
#endif
#ifdef FIELD_A64
  int runA64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_B64
  int runB64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_C64
  int runC64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
             util::MultiIndexMap* m);
#endif
#ifdef FIELD_AB64
  int runAB64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_BC64
  int runBC64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_AC64
  int runAC64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
              util::MultiIndexMap* m);
#endif
#ifdef FIELD_CRT64
  int runCRT64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
               util::MultiIndexMap* m);
#endif
#ifdef FIELD_GOLDILOCKS64
  int runGoldilocks64(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
                      util::MultiIndexMap* m);
#endif

  /**
   * @brief Entry point to interpolation engine. Instantiates and runs the
   *        templated compilation, calibration, and interpolation pipeline.
   */
  template <typename F>
  int runWithField(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
                   util::MultiIndexMap* mmap) {
    util::MultiIndexMap& m = *mmap;

    recordFieldMetadata<F>(m);
    const typename F::ubase_type seed = initRandomSeed<F>(m);

    boost::shared_ptr<eval::Evaluator<F> > evalPtr =
        compileEvaluator<F>(ctxtPtr, m);
    if (!evalPtr) {
      return 1;
    }

    boost::shared_ptr<complexity::PerfRegistry> perfRegistry =
        calibrateBenchmarks<F>(*evalPtr, m);

    executeInterpolation<F>(*evalPtr, perfRegistry,
                            static_cast<uint64_t>(seed), m);
    return 0;
  }

  int run(const boost::shared_ptr<context::InterpContext>& ctxtPtr,
          util::MultiIndexMap* m);

 private:
  template <typename F>
  void recordFieldMetadata(util::MultiIndexMap& m) const {
    LAPP1_ << "Field element stack memory footprint is " << sizeof(F)
           << " bytes.";
    m["field"]["name"] = F::getName();
    m["field"]["sizeof"] = sizeof(F);
    LAPP2_ << "Field has " << std::fixed << std::setprecision(2) << F::getSize()
           << " or ~2^"
           << log(static_cast<long double>(F::getSize())) / log(2.0L)
           << " number of elements";
    m["field"]["size"] = F::getSize();

    const unsigned int order = math::field::getFourierOrder<F>();
    LAPP_ << "Field Fourier order " << order;
    m["field"]["fourier_order"] = order;
  }

  template <typename F>
  typename F::ubase_type initRandomSeed(util::MultiIndexMap& m) const {
    typename F::ubase_type seed =
        interpProfile_->getRandomSeed()
            ? *(interpProfile_->getRandomSeed())
            : static_cast<typename F::ubase_type>(std::time(0));
    math::random<typename F::ubase_type>::setSeed(seed);
    LAPP1_ << "Set random seed to " << seed;
    m["seed"] = seed;
    return seed;
  }

  template <typename F>
  boost::shared_ptr<eval::Evaluator<F> > compileEvaluator(
      const boost::shared_ptr<context::InterpContext>& ctxtPtr,
      util::MultiIndexMap& m) const {
    LAPP1_ << "Compiling statements into bytecode...";

    eval::CodeGenerator<F> cg(ctxtPtr);
    boost::shared_ptr<eval::Evaluator<F> > evalPtr = cg.getEvaluator();
    if (!evalPtr) {
      LERR_ << "Not able to build evaluator from parsed in context";
      return evalPtr;
    }
    eval::Evaluator<F>& bbeval = *evalPtr;

    const boost::optional<std::string>& asmFileName =
        interpProfile_->getAsmFileName();
    if (asmFileName) {
      LAPP1_ << "Writing bytecode assembly file '" << *(asmFileName) << "'";
      std::ofstream ofile(asmFileName->c_str(), std::ios::out);
      if (ofile.fail()) {
        LERR_ << "Error opening file '" << *(asmFileName) << "' for writing.";
        return boost::shared_ptr<eval::Evaluator<F> >();
      }
      eval::InstructionPrinter ip(ofile, bbeval.getAnnotation());
      bbeval.traceWith(ip);
      ofile.close();
    } else {
      LAPP2_ << "No assembly file specified, skipping bytecode dump.";
    }

    eval::InstructionCounter<F> counter;
    bbeval.traceWith(counter);

    util::MultiIndexMap& vm = m["evaluator"]["instructions"];
    const int totNumInstr = bbeval.getCodeSize();
    LAPP2_ << "Instructions used by the evaluator (total " << totNumInstr
           << "):";
    for (int i = 0; i < eval::InstructionEnum::NUM_ENUMS; ++i) {
      eval::InstructionEnum instrType(i);
      const int count = counter.getCount(instrType);
      if (count > 0) {
        util::MultiIndexMap minstr;
        minstr["name"] = instrType;
        minstr["occurs"] = count;
        vm += minstr;

        LAPP2_ << "  " << std::setw(7) << instrType << " - " << std::setw(5)
               << std::right << count << " times (" << std::right
               << std::setw(5) << std::fixed << std::setprecision(2)
               << count * 100.0 / totNumInstr << "%)";
      }
    }

    const int nVars = bbeval.getNumberOfVariables();
    m["evaluator"]["variable"]["unbounded"] = nVars;
    LAPP1_ << "Number of unbound variables is " << nVars;
    LAPP2_ << "Data block size is " << bbeval.getDataSize();
    m["evaluator"]["datasize"] = bbeval.getDataSize();
    LAPP2_ << "Code block size is " << bbeval.getCodeSize();
    m["evaluator"]["codesize"] = bbeval.getCodeSize();

    LAPP1_ << "Checking if interpolant is identically zero ...";
    const int kNumZeroChecks = 100;
    std::vector<F> pointSet(nVars);
    int check = 0;
    for (; check < kNumZeroChecks; ++check) {
      for (int i = 0; i < nVars; ++i) {
        pointSet[i].setTo(math::primes[check * nVars + i]);
      }
      if (!bbeval(pointSet.data()).template is<0>()) break;
    }
    if (check >= kNumZeroChecks) {
      std::ostringstream oss;
      oss << "The input evaluates to zero (" << kNumZeroChecks
          << " times check). Exiting...";
      LERR_ << oss.str();
      throw std::runtime_error(oss.str());
    }
    LAPP1_ << "  no. Found non zero point on try " << (check + 1);

    return evalPtr;
  }

  template <typename F>
  boost::shared_ptr<complexity::PerfRegistry> calibrateBenchmarks(
      eval::Evaluator<F>& bbeval, util::MultiIndexMap& m) const {
    using namespace complexity;
    boost::shared_ptr<PerfRegistry> perfRegistry(new PerfRegistry());
    perfRegistry->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SETUP);
    perfRegistry->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
    perfRegistry->registerAlg<BigONLogN2Equation>(
        AlgEnum::VAL_OF_VAND_FFT_SETUP);
    perfRegistry->registerAlg<BigONLogN2Equation>(
        AlgEnum::VAL_OF_VAND_FFT_SOLVE);
    perfRegistry->registerAlg<BigOLinearEquation>(AlgEnum::VAL_OF_EVAL);

    const double kBenchTimeLimit = 5.0;
    const unsigned int kBenchPrecisionDigits = 6;
    // Use a 1-thread pool for per-core complexity calibration so QUAD vs FFT
    // crossover equations are apples-to-apples during Option 1 batch solves
    // and avoid threshold kinks in Estimator regression.
    util::ThreadPool seqBenchPool(1);

    auto runBench = [&](AlgEnum algEnum, const char* algKey,
                        const TestFunction& fn, util::MultiIndexMap& outNode) {
      LAPP1_ << "Benchmarking " << algEnum << " for up to " << kBenchTimeLimit
             << " sec (target " << kBenchPrecisionDigits << " digits precision)";
      perfRegistry->exercise(algKey, fn, kBenchTimeLimit,
                             kBenchPrecisionDigits);
      const Equation* eq = perfRegistry->getEquation(algKey);
      if (eq) {
        LAPP1_ << "  equation " << *eq << " (" << eq->getPrecisionDigits()
               << " digits precision)";
        outNode = *eq;
      } else {
        LWRN_ << "  equation NULL";
        outNode = "NULL";
      }
    };

    runBench(AlgEnum::VAND_QUAD_SETUP, AlgEnum::VAL_OF_VAND_QUAD_SETUP,
             operation::vandermonde::QuadSetup<F>(&seqBenchPool),
             m["vandermonde"]["quad"]["setup"]["speed"]["equation"]);
    runBench(AlgEnum::VAND_QUAD_SOLVE, AlgEnum::VAL_OF_VAND_QUAD_SOLVE,
             operation::vandermonde::QuadSolve<F>(&seqBenchPool),
             m["vandermonde"]["quad"]["solve"]["speed"]["equation"]);
    runBench(AlgEnum::VAND_FFT_SETUP, AlgEnum::VAL_OF_VAND_FFT_SETUP,
             operation::vandermonde::FFTSetup<F>(&seqBenchPool),
             m["vandermonde"]["fft"]["setup"]["speed"]["equation"]);
    runBench(AlgEnum::VAND_FFT_SOLVE, AlgEnum::VAL_OF_VAND_FFT_SOLVE,
             operation::vandermonde::FFTSolve<F>(&seqBenchPool),
             m["vandermonde"]["fft"]["solve"]["speed"]["equation"]);
    runBench(AlgEnum::EVAL, AlgEnum::VAL_OF_EVAL,
             operation::eval::Evaluator<F>(bbeval),
             m["evaluator"]["speed"]["equation"]);

    return perfRegistry;
  }

  template <typename F>
  void executeInterpolation(
      eval::Evaluator<F>& bbeval,
      const boost::shared_ptr<complexity::PerfRegistry>& perfRegistry,
      uint64_t seed, util::MultiIndexMap& m) {
    interp::Interpolator<F> interp(
        getVandermondeFactory<F>(perfRegistry), getInterpPolynomialOrder<F>(),
        interpProfile_->getPrunningChoice(), interpProfile_->getVerifyStage(),
        interpProfile_->getVerifyFinal(), interpProfile_->getNumThreads(),
        perfRegistry, seed);

    if (interp.getNumThreads() > 1u) {
      const double speedup = interp.calibrateParallelSpeedup();
      LAPP1_ << "Using " << interp.getNumThreads()
             << " thread(s) for interpolation (measured parallel speedup: "
             << std::fixed << std::setprecision(2) << speedup << "x)"
             << std::defaultfloat;
    } else {
      LAPP1_ << "Using " << interp.getNumThreads()
             << " thread(s) for interpolation";
    }
    m["threads"] = interp.getNumThreads();
    LAPP1_ << "--- Interpolating ---";

    boost::shared_ptr<algebra::Polynomial<F> const> pol =
        interp.template interpolate<eval::Evaluator<F> >(bbeval);

    LAPP_ << "Final polynomial has " << pol->getNumberOfTerms() << " term(s)";
    m["result"]["nterms"] = pol->getNumberOfTerms();
    m["result"]["polynomial"] = *pol;
  }

 public:

  /**
   * @brief Return polynomial ordering functor
   */
  template <typename F>
  typename algebra::PartialPolynomial<F>::OrderByFunctor
  getInterpPolynomialOrder() const {
    switch (interpProfile_->getVarOrder().getId()) {
      case interp::VarOrderEnum::MAX_DEGREE:
        return typename algebra::PartialPolynomial<F>::MaxDegOrder();
      case interp::VarOrderEnum::MIN_DEGREE:
        return typename algebra::PartialPolynomial<F>::MinDegOrder();
      case interp::VarOrderEnum::MIN_TERMS:
        return typename algebra::PartialPolynomial<F>::MinTermsOrder();
      case interp::VarOrderEnum::ORIGINAL:
        return typename algebra::PartialPolynomial<F>::OriginalOrder();
      case interp::VarOrderEnum::PREDICT_NUM_EVAL_POINTS:
      case interp::VarOrderEnum::MAX_TERMS:
      default:
        break;
    }
    return typename algebra::PartialPolynomial<F>::MaxTermsOrder();
  }

  /**
   * @brief Return vandermonde factory based on interpolation profile
   */
  template <typename F>
  boost::shared_ptr<interp::VandSolverFactory<F> > getVandermondeFactory(
      const boost::shared_ptr<complexity::PerfRegistry>& perfRegistry) {
    switch (interpProfile_->getVandermondeSolver().getId()) {
      case interp::VandSolveTypeEnum::QUAD:
        return boost::shared_ptr<interp::VandSolverFactory<F> >(
            new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::QUAD,
                                             perfRegistry));
      case interp::VandSolveTypeEnum::FFT:
        return boost::shared_ptr<interp::VandSolverFactory<F> >(
            new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::FFT,
                                             perfRegistry));
      case interp::VandSolveTypeEnum::BEST:
      default:
        break;
    }
    return boost::shared_ptr<interp::VandSolverFactory<F> >(
        new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::BEST,
                                         perfRegistry));
  }
};  // class Interpolation

}  // namespace run

#undef LOG_MODULE

#endif  // NTRP_RUN_INTERPOLATION_H_
