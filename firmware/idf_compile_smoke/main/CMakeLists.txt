idf_component_register(
    SRCS "app_main.cpp"
    REQUIRES wfrac_api wfrac_client wfrac_device_model wfrac_protocol wfrac_transport wfrac_transport_espidf wfrac_time_espidf wfrac_matter_adapter wfrac_persistence_espidf esp_timer
)

if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()

target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../../components/wfrac_transport_espidf/src")

# Smoke target only. Require the witness even with section garbage collection.
target_link_options(${COMPONENT_LIB} INTERFACE
    "LINKER:--require-defined=wfrac_profiled_runtime_link_witness"
    "LINKER:--require-defined=wfrac_synchronous_handoff_link_witness")

# The ELF target is created by project() after component registration. Run
# this check in the top-level directory after that target exists.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/check-profiled-witness.cmake" CONTENT [=[
execute_process(COMMAND "${NM}" -C --defined-only "${ELF}"
    RESULT_VARIABLE result OUTPUT_VARIABLE symbols ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "ELF nm failed: ${result} ${error}")
endif()
foreach(required IN ITEMS
    "wfrac_profiled_runtime_link_witness"
    "wfrac_synchronous_handoff_link_witness"
    "synchronous_operation<SmokeHandoffClock, SmokeHandoffBackend>"
    "wfrac_client::ProfiledDeviceBinding::initialize("
    "wfrac_client::RuntimeOrchestrator::initialize_profiled("
    "wfrac_client::RuntimeOrchestrator::enqueue("
    "wfrac_client::RuntimeOrchestrator::step()"
    "wfrac_transport_espidf::EspHttpTransport::EspHttpTransport("
    "wfrac_transport_espidf::EspHttpTransport::perform("
    "wfrac_time_espidf::EspSystemTimeProvider::now()"
    "SmokeMonotonicClock::now_ms()"
    "esp_timer_get_time")
    string(FIND "${symbols}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Missing defined final ELF witness: ${required}")
    endif()
    message(STATUS "P1 final ELF defined: ${required}")
endforeach()
]=])

function(wfrac_attach_profiled_witness_check)
    idf_build_get_property(project_elf EXECUTABLE)
    if(NOT TARGET "${project_elf}" OR NOT CMAKE_NM)
        message(FATAL_ERROR "P1 final ELF target or toolchain nm unavailable")
    endif()
    add_custom_command(TARGET "${project_elf}" POST_BUILD
        COMMAND "${CMAKE_COMMAND}" "-DNM=${CMAKE_NM}"
            "-DELF=$<TARGET_FILE:${project_elf}>"
            -P "${CMAKE_BINARY_DIR}/check-profiled-witness.cmake"
        VERBATIM)
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL wfrac_attach_profiled_witness_check)
