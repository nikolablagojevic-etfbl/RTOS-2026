cmake_minimum_required(VERSION 3.16)
project(fuse_factory C)

set(CMAKE_C_STANDARD 11)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FUSE3 REQUIRED fuse3)
find_package(Threads REQUIRED)

include_directories(src ${FUSE3_INCLUDE_DIRS})
add_compile_options(-Wall -g)

set(MODEL_FILES
    src/model/types.c
    src/model/catalog.c
    src/model/controller.c
    src/model/plant.c
    src/xml/xml_parser.c
    src/config/config.c
    src/sim/sim.c
)

add_executable(fuse_factory src/main.c src/fs/fs_ops.c src/fs/path.c ${MODEL_FILES})
target_link_libraries(fuse_factory ${FUSE3_LIBRARIES} Threads::Threads)

add_executable(test_model src/tests/test_model.c ${MODEL_FILES})
target_link_libraries(test_model Threads::Threads)

add_executable(test_config src/tests/test_config.c ${MODEL_FILES})
target_link_libraries(test_config Threads::Threads)
