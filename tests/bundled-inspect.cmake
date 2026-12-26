# The built app loads its bundled plugins and lists. WORK is replaced by an
# empty home, so the user's settings, plugins and lists do not matter.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(TO_NATIVE_PATH "${WORK}" profile)

function(inspect_link link)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env --unset=LUCH_PLUGINS_DIR --unset=LUCH_LISTS_DIR
                "HOME=${WORK}" "CFFIXED_USER_HOME=${WORK}" "USERPROFILE=${profile}"
                "${LUCH}" --inspect "${link}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "Bundle inspection failed: ${errors}")
    endif()
    set(report "${output}" PARENT_SCOPE)
endfunction()

function(expect_url expected)
    string(JSON url GET "${report}" payload url)
    if(NOT url STREQUAL expected)
        message(FATAL_ERROR "Expected ${expected}: ${report}")
    endif()
endfunction()

inspect_link("https://example.com/shop?utm_source=town&item=42#details")
expect_url("https://example.com/shop?item=42#details")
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
if(debounce_index LESS 0 OR clean_index LESS 0)
    message(FATAL_ERROR "Bundle plugins missing: ${report}")
endif()

# Needs debounce.json to unwrap the link and public_suffix_list.dat to accept
# its destination.
inspect_link("https://go.redirectingat.com/?url=https%3A%2F%2Fshop.example.com%2Fitem%3Fid%3D42%26utm_source%3Dtown")
expect_url("https://shop.example.com/item?id=42")
