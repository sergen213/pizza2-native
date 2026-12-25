# The game itself has nothing that runs, loads or imitates the original program: cmake -DNM=nm -DGAME=pizza2-native -DTEST=original_driver -P only_native.cmake
cmake_minimum_required(VERSION 3.30)
# TEST has all of it; so a name that changes is noticed here.
set(names pc2_enter pc2_thunk_entry pc2_dispatch guest::use_original_code guest::load_module guest::alloc_code guest::patch guest::make_com_object win32::register_kernel32
    win32::register_user32 win32::register_ddraw win32::create_direct_sound original_program::start_game)
foreach(program GAME TEST)
    execute_process(COMMAND ${NM} -C ${${program}} OUTPUT_VARIABLE symbols COMMAND_ERROR_IS_FATAL ANY)
    if(NOT symbols MATCHES "pc2::guest::thiscall")
        message(FATAL_ERROR "${${program}} has no symbols to look at")
    endif()
    foreach(name ${names})
        string(FIND "${symbols}" "${name}" at)
        if("${program}" STREQUAL "GAME" AND NOT at EQUAL -1)
            message(SEND_ERROR "${GAME} contains ${name}")
        elseif("${program}" STREQUAL "TEST" AND at EQUAL -1)
            message(SEND_ERROR "${TEST} does not contain ${name}: this list has to be corrected")
        endif()
    endforeach()
endforeach()
