set(CHAPTER_PARSER_SOURCES
  ParserLinkStubs.cpp
  ${REPO_ROOT}/lib/Epub/Epub/Page.cpp
  ${REPO_ROOT}/lib/Epub/Epub/blocks/TextBlock.cpp
  ${REPO_ROOT}/lib/Epub/Epub/CjkBreaks.cpp
  ${REPO_ROOT}/lib/MiniBidi/BidiUtils.cpp
  ${REPO_ROOT}/lib/MiniBidi/minibidi.c
  ${REPO_ROOT}/lib/Epub/Epub/parsers/ChapterHtmlSlimParser.cpp
  ${REPO_ROOT}/lib/Epub/Epub/css/CssParser.cpp
  ${REPO_ROOT}/lib/Epub/Epub/ParsedText.cpp
  ${REPO_ROOT}/lib/Epub/Epub/WordStore.cpp
  ${REPO_ROOT}/lib/Epub/Epub/converters/ImageDimsProbe.cpp
  ${REPO_ROOT}/lib/Epub/Epub/converters/ImageToFramebufferDecoder.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

set(CHAPTER_PARSER_INCLUDES
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Epub/Epub
  ${REPO_ROOT}/lib/Epub/Epub/parsers
  ${REPO_ROOT}/lib/Epub/Epub/css
  ${REPO_ROOT}/lib/AsciiText
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/Serialization
  ${REPO_ROOT}/lib/MiniBidi
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/lib/XmlParserUtils
  ${REPO_ROOT}/lib/ZipFile
)

add_executable(ChapterHtmlSlimParserTest
  ChapterHtmlSlimParserTest.cpp
  DictionaryHtmlPagesTest.cpp
  ${REPO_ROOT}/src/util/DictHtmlPages.cpp
  ${CHAPTER_PARSER_SOURCES}
)
target_include_directories(ChapterHtmlSlimParserTest PRIVATE ${CHAPTER_PARSER_INCLUDES})
target_link_libraries(ChapterHtmlSlimParserTest PRIVATE crosspoint_test_common GTest::gtest_main expat)
gtest_discover_tests(ChapterHtmlSlimParserTest)

add_executable(TocHeadingLayoutSmoke TocHeadingLayoutSmoke.cpp ${CHAPTER_PARSER_SOURCES})
target_include_directories(TocHeadingLayoutSmoke PRIVATE ${CHAPTER_PARSER_INCLUDES})
target_link_libraries(TocHeadingLayoutSmoke PRIVATE crosspoint_test_common expat)
target_compile_options(TocHeadingLayoutSmoke PRIVATE -UNDEBUG)
add_test(NAME TocHeadingLayoutSmoke
  COMMAND TocHeadingLayoutSmoke ${CMAKE_CURRENT_BINARY_DIR}/toc-heading-smoke.xhtml)
