cmake_minimum_required(VERSION 4.3.2)

target_sources(openclaw
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Race.h
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceLobby.h
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceNet.h
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceUi.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Race.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceLobby.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceNet.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RaceUi.cpp
)
