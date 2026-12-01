# Runs necwb_engine_check compare --engines on the outputs in tests/data/engine-check, changed
# case by case: a deck on the differences list passes only while both outputs parse alike and
# its values differ. A missing, empty or truncated output fails it, listed or not, and so does
# a difference that is not listed.
# Usage: cmake -DCHECK=<necwb_engine_check> -DDATA=<tests/data/engine-check> -DWORK=<folder>
#              -P EngineCheckTests.cmake

set(failures 0)
set(deck gm-repeat-translate)

# Copies the data into WORK/<name>, applies the change, runs the check and compares its exit
# code (0 or "fail") with what is expected, and that a failure names the deck.
function(check_case name expected change)
    set(folder "${WORK}/${name}")
    file(REMOVE_RECURSE "${folder}")
    file(COPY "${DATA}/" DESTINATION "${folder}")
    set(onec "${folder}/opennec/${deck}.out")
    if(change STREQUAL "missing")
        file(REMOVE "${onec}")
    elseif(change STREQUAL "empty")
        file(WRITE "${onec}" "")
    elseif(change STREQUAL "truncated")
        file(SIZE "${onec}" size)
        math(EXPR half "${size} / 2")
        file(READ "${onec}" text LIMIT ${half})
        file(WRITE "${onec}" "${text}")
    elseif(change STREQUAL "unlisted")
        file(WRITE "${folder}/engine-differences.txt" "# nothing listed\n")
    endif()
    execute_process(
        COMMAND "${CHECK}" compare --engines "${folder}/engine-differences.txt" "${folder}/decks"
            "${folder}/nec2c" "${folder}/opennec"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output)
    set(passed FALSE)
    if(expected STREQUAL "0" AND result EQUAL 0 AND output MATCHES "known difference ${deck}")
        set(passed TRUE)
    elseif(expected STREQUAL "fail" AND NOT result EQUAL 0 AND output MATCHES "(FAIL|DIFFERENT) ${deck}")
        set(passed TRUE)
    endif()
    if(passed)
        message(STATUS "PASS ${name}: exit ${result}")
    else()
        message(STATUS "FAIL ${name}: expected ${expected}, exit ${result}\n${output}")
        math(EXPR count "${failures} + 1")
        set(failures ${count} PARENT_SCOPE)
    endif()
endfunction()

check_case(listed-differs 0 none)
check_case(listed-missing fail missing)
check_case(listed-empty fail empty)
check_case(listed-truncated fail truncated)
check_case(unlisted-differs fail unlisted)

if(failures GREATER 0)
    message(FATAL_ERROR "${failures} engine check cases failed")
endif()
