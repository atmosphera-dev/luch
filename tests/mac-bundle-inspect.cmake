execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env --unset=LUCH_PLUGINS_DIR --unset=LUCH_LISTS_DIR
            "${LUCH}" --inspect "https://example.com/shop?utm_source=town&item=42#details"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE errors)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "Bundle inspection failed: ${errors}")
endif()

string(JSON url GET "${report}" payload url)
string(JSON count LENGTH "${report}" roster)
set(found "")
if(count GREATER 0)
    math(EXPR last "${count} - 1")
    foreach(index RANGE ${last})
        string(JSON id GET "${report}" roster ${index} id)
        string(JSON loaded GET "${report}" roster ${index} loaded)
        if(loaded)
            list(APPEND found "${id}")
        endif()
    endforeach()
endif()
list(FIND found debounce debounce_index)
list(FIND found brave-clean-url clean_index)
if(debounce_index LESS 0 OR clean_index LESS 0 OR
    NOT url STREQUAL "https://example.com/shop?item=42#details")
    message(FATAL_ERROR "Bundle plugins or lists missing: ${report}")
endif()
