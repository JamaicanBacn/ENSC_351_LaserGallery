include_directories(include)
find_package(ALSA REQUIRED)

file(GLOB MY_SOURCES "src/*.c")
add_executable( ENSC351_GALLERY ${MY_SOURCES})

target_link_libraries( ENSC351_GALLERY PRIVATE asound hal gpiod m)

set(LASER_GALLERY_DEPLOY_DIR "$ENV{HOME}/public/ENSC351_PROJECT_STAGE" CACHE PATH
    "Directory for the game, audio assets, and launcher")
    
add_custom_command(TARGET ENSC351_GALLERY POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${LASER_GALLERY_DEPLOY_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy
        "$<TARGET_FILE:ENSC351_GALLERY>" "${LASER_GALLERY_DEPLOY_DIR}/"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/wave-files" "${LASER_GALLERY_DEPLOY_DIR}/wave-files"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/SetUps" "${LASER_GALLERY_DEPLOY_DIR}/SetUps"
    COMMENT "Staging the game, audio assets, and launcher"
    VERBATIM)
