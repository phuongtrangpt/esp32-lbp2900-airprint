cmake_minimum_required(VERSION 3.16)
project(lbp2900_page_encoder LANGUAGES C)

set(components "${CMAKE_CURRENT_SOURCE_DIR}/../../components")
add_library(lbp2900_page_encoder STATIC
    page_encoder.c
    protocol.c
    "${components}/capt/vendor/hiscoa-common.c"
    "${components}/capt/vendor/hiscoa-compress.c")
target_compile_features(lbp2900_page_encoder PUBLIC c_std_11)
target_include_directories(lbp2900_page_encoder
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${components}/capt/vendor" "${components}/printers")
set_target_properties(lbp2900_page_encoder PROPERTIES POSITION_INDEPENDENT_CODE ON)
