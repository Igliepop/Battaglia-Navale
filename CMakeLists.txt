cmake_minimum_required(VERSION 3.24)

project(BattagliaNavale LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(BattagliaNavale main.cpp)

if(APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RAYLIB REQUIRED IMPORTED_TARGET raylib)
    find_package(SFML 3 REQUIRED COMPONENTS Network)

    target_link_libraries(BattagliaNavale PRIVATE
            PkgConfig::RAYLIB
            SFML::Network
    )

    file(COPY "${CMAKE_SOURCE_DIR}/resources"
            DESTINATION "${CMAKE_BINARY_DIR}")
else()
    find_package(raylib CONFIG REQUIRED)
    find_package(SFML 3 CONFIG REQUIRED COMPONENTS Network)

    target_link_libraries(BattagliaNavale PRIVATE
            raylib
            SFML::Network
    )

    add_custom_command(TARGET BattagliaNavale POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_SOURCE_DIR}/resources"
                    "$<TARGET_FILE_DIR:BattagliaNavale>/resources"
            VERBATIM
    )
endif()
