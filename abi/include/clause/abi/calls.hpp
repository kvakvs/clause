#pragma once
#include "v1.hpp"

namespace clause::abi::v1 {
// Selection failures stay local control flow; typed reasons identify the admitted Erlang error outcomes.
enum class ErrorReason : std::uint8_t {
    function_clause = 1,
    badmatch = 2,
    badarg = 3,
    badarg_value = 4,
    badarith = 5,
    badmap = 6,
    badkey = 7,
    badrecord = 8,
    case_clause = 9,
    if_clause = 10,
    // erlang:error/1,2,3, exit/1 and throw/1: the payload is the whole reason and the ID selects the class.
    raised_error = 11,
    raised_exit = 12,
    raised_throw = 13,
    // A try's `of` clauses did not match; the payload is the body value.
    try_clause = 14,
    // No `else` clause of a maybe matched; the payload is the unmatched value.
    else_clause = 15,
    // A comprehension generator's input is not a list (its remaining tail is the payload), a filter returned a
    // non-boolean (the payload), or zipped generators ran out unevenly (the payload is the tuple of their inputs).
    bad_generator = 16,
    bad_filter = 17,
    bad_generators = 18,
    // An integer result beyond the ERTS size limit (error:system_limit).
    system_limit = 19,
    // A native record lacks a field; the payload is {{Module, Name}, Field}.
    badfield = 20,
    // An external native record construction gave no value to a field without default; same payload.
    novalue = 21,
    // A call of a value that is not a function (payload: the value), of a fun with another arity (payload:
    // {Fun, Args}), or of an external fun whose function the program does not export (no payload).
    badfun = 22,
    badarity = 23,
    undef = 24,
    // A receive timeout that is neither infinity nor an integer in 0..4294967295.
    timeout_value = 25
};
} // namespace clause::abi::v1

// Native C++ services borrow a live context; generated code never inspects its layout.
std::uint8_t CLAUSE_call_failed_v2(void *context) noexcept;
// Preserve the first error; payload reasons (badmatch, case_clause, ...) retain ownership before root cleanup.
std::uint8_t CLAUSE_raise_v2(void *context, clause::abi::v1::ErrorReason reason,
                             clause::abi::v1::TermWord value) noexcept;
// Turn the pending Erlang exception into the value of `catch Expr` in `output` and clear the channel;
// halts and infrastructure failures stay pending and return a nonzero status.
std::uint8_t CLAUSE_catch_v1(void *context, clause::abi::v1::TermWord *output) noexcept;
// Move the pending Erlang exception into its class atom, reason and stack trace terms (try ... catch) and clear
// the channel; halts and infrastructure failures stay pending and return a nonzero status.
std::uint8_t CLAUSE_exception_v2(void *context, clause::abi::v1::TermWord *exception_class,
                                 clause::abi::v1::TermWord *reason, clause::abi::v1::TermWord *stack) noexcept;
// CLAUSE_exception_v2 for a try whose catch clauses bind no stack trace (lazy stack traces): `stack` gets the
// trace term only when the exception carries one or frame arguments; otherwise it gets the atom undefined and the
// captured frames wait in the context, where only CLAUSE_rethrow_v1 reads them.
std::uint8_t CLAUSE_caught_v1(void *context, clause::abi::v1::TermWord *exception_class,
                              clause::abi::v1::TermWord *reason, clause::abi::v1::TermWord *stack) noexcept;
// Raise the exception CLAUSE_caught_v1 took again when no catch clause matched: with the kept frames when `stack`
// is the atom undefined, with the stack term otherwise. Guards alone may run between the two calls.
std::uint8_t CLAUSE_rethrow_v1(void *context, clause::abi::v1::TermWord exception_class,
                               clause::abi::v1::TermWord reason, clause::abi::v1::TermWord stack) noexcept;
// Raise Class:Reason with a given stack trace (erlang:raise/3, or a try with no matching catch clause). An invalid
// class or malformed stack records nothing and returns a nonzero status: raise/3 then evaluates to badarg.
std::uint8_t CLAUSE_reraise_v2(void *context, clause::abi::v1::TermWord exception_class,
                               clause::abi::v1::TermWord reason, clause::abi::v1::TermWord stack) noexcept;
// Raise erlang:error/2,3: a list `arguments` replaces the arity in the top stack frame, any other term is ignored.
std::uint8_t CLAUSE_error_v1(void *context, clause::abi::v1::TermWord reason,
                             clause::abi::v1::TermWord arguments) noexcept;
