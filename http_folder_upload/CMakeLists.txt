cmake_minimum_required(VERSION 3.16)
project(app_simple_http_folder_upload CXX)



list(APPEND library_source
   _.cpp
   _.h
   ##_library.h
   #_factory.cpp
   application.cpp
   application.h
   command.cpp
   command.h
   #command_document.cpp
   #command_document.h
   #command_list2.cpp
   #command_list2.h
   #computer_list2.cpp
   #computer_list2.h
   document.cpp
   document.h
   platform.cpp
   platform.h
   frame.cpp
   frame.h
        impact.cpp
        impact.h
        impact_folder_path.cpp
        impact_folder_path.h
        impact_netnode_url.cpp
        impact_netnode_url.h
        impact_path.cpp
        impact_path.h
        impact_start_button.cpp
        impact_start_button.h
        incoming_socket.cpp
        incoming_socket.h
        incoming_socket_thread.cpp
        incoming_socket_thread.h
   #interface_list2.cpp
   #interface_list2.h
        main_document.cpp
        main_document.h
   main_frame.cpp
   main_frame.h
   main_impact.cpp
   main_impact.h
        socket.cpp
        socket.h
   tab_impact.cpp
   tab_impact.h
   )


if(${WIN32})
   set(LIBCXX_TARGETING_MSVC ON)
else ()
   set(LIBCXX_TARGETING_MSVC OFF)
endif ()


add_library(${PROJECT_NAME} SHARED ${library_source})
#add_library(static_${PROJECT_NAME} STATIC ${library_source})




#if(${LINUX} OR ${__BSD__})


   #add_custom_command(
      #OUTPUT ${PROJECT_SOURCE_DIR}/.link_object/_matter.zip.o
      #COMMAND ${APPLICATION_BUILD_HELPER_BINARY} --prepare-application ${PROJECT_SOURCE_DIR}
      #COMMENT "Generating ${PROJECT_SOURCE_DIR}/.link_object/_matter.zip.o"
   #)

   #target_sources(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/.link_object/_matter.zip.o)

#endif()





target_precompile_headers(${PROJECT_NAME} PRIVATE platform.h)
#target_precompile_headers(static_${PROJECT_NAME} PRIVATE platform.h)

set_target_properties(app_simple_http_folder_upload PROPERTIES LINKER_LANGUAGE CXX)
#target_compile_definitions(static_${PROJECT_NAME} PRIVATE CUBE)


list(APPEND app_simple_http_folder_upload_references
   acme
   apex
   aqua
   aura
   axis
   berg
   bred
   core
   )

if(${WIN32})



   if(MSVC)


      target_compile_options(${PROJECT_NAME} PRIVATE     "/MD$<$<CONFIG:Debug>:d>")
      target_link_options(${PROJECT_NAME} PRIVATE     "/DEFAULTLIB:msvcrt$<$<CONFIG:Debug>:d>")
      target_link_options(${PROJECT_NAME} PRIVATE     "/SUBSYSTEM:WINDOWS")
      target_link_options(${PROJECT_NAME} PRIVATE     "/bigobj")
      target_link_options(${PROJECT_NAME} PRIVATE     "/IMPLIB:${LIBRARY_OUTPUT_PATH}/${PROJECT_NAME}.lib")
      target_link_options(${PROJECT_NAME} PRIVATE     "/DEF:${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.def")


   else()


      target_link_options(${PROJECT_NAME} PRIVATE "-mwindows")
      target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.def")


   endif()



   target_link_libraries(${PROJECT_NAME} PRIVATE ${app_simple_http_folder_upload_references})
   add_dependencies(app_simple_http_folder_upload draw2d_gdiplus imaging_wic)
elseif (${LINUX} OR ${__BSD__} OR ${__ANDROID__} OR ${__SUNOS__} OR ${__HAIKU__})
   target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fpermissive  ${EXTRA_CXX_TARGET_COMPILER_OPTIONS}>)
   #target_link_options(${PROJECT_NAME} PRIVATE -Wl,-rpath=$ORIGIN)
   target_link_libraries(${PROJECT_NAME} PRIVATE ${app_simple_http_folder_upload_references})
   target_link_options(${PROJECT_NAME} PRIVATE -Wl,-z,defs)
   add_dependencies(app_simple_http_folder_upload draw2d_cairo imaging_freeimage)
endif ()

add_dependencies(app_simple_http_folder_upload experience_core)
add_dependencies(app_simple_http_folder_upload networking_bsd)

list(APPEND library_link_directories
   ${LIBRARY_OUTPUT_PATH}
   ${CMAKE_CURRENT_SOURCE_DIR}/../../../operating_system/storage-${OPERATING_SYSTEM_NAME}/library/x64/basis
   ${CMAKE_CURRENT_SOURCE_DIR}/../../../operating_system/storage-${OPERATING_SYSTEM_NAME}/third/library/x64/basis
   )


target_link_directories(app_simple_http_folder_upload PRIVATE ${library_link_directories})


list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR})
list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR}/..)
list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR}/../..)

target_include_directories(${PROJECT_NAME} PRIVATE ${library_include_directories})
#target_include_directories(static_${PROJECT_NAME} PRIVATE ${library_include_directories})




list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR})
list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR}/..)
list(APPEND library_include_directories ${CMAKE_CURRENT_SOURCE_DIR}/../..)

target_include_directories(${PROJECT_NAME} PRIVATE ${library_include_directories})
#target_include_directories(static_${PROJECT_NAME} PRIVATE ${library_include_directories})



target_compile_definitions(${PROJECT_NAME} PRIVATE _${PROJECT_NAME}_project)
target_compile_definitions(app_simple_http_folder_upload PRIVATE UNICODE)
target_compile_definitions(app_simple_http_folder_upload PRIVATE _UNICODE)



add_subdirectory(__implement)

