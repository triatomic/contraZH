set(ZLIB_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/zlib-1.1.4-src/ZLib)

FetchContent_Populate(zlib DOWNLOAD_EXTRACT_TIMESTAMP
    GIT_REPOSITORY https://github.com/TheSuperHackers/zlib-1.1.4
    GIT_TAG        ac753eee3990a2f592bd4807ff0b30ff572c2104
    SOURCE_DIR     ${ZLIB_DIR}
)

add_library(libzlib STATIC)

target_sources(libzlib PRIVATE
    "${ZLIB_DIR}/adler32.c"
    "${ZLIB_DIR}/compress.c"
    "${ZLIB_DIR}/crc32.c"
    "${ZLIB_DIR}/gzio.c"
    "${ZLIB_DIR}/uncompr.c"
    "${ZLIB_DIR}/deflate.c"
    "${ZLIB_DIR}/trees.c"
    "${ZLIB_DIR}/zutil.c"
    "${ZLIB_DIR}/inflate.c"
    "${ZLIB_DIR}/infblock.c"
    "${ZLIB_DIR}/inftrees.c"
    "${ZLIB_DIR}/infcodes.c"
    "${ZLIB_DIR}/infutil.c"
    "${ZLIB_DIR}/inffast.c"
)

target_include_directories(libzlib PUBLIC ${ZLIB_DIR})

target_compile_definitions(libzlib PUBLIC Z_PREFIX)

# Z_PREFIX in zlib 1.1.4 leaves these names bare, so they clash with a second zlib in the link (a static Qt brings one).
foreach(_zlib_bare_name
    _dist_code _length_code _tr_align _tr_flush_block _tr_init _tr_stored_block _tr_tally
    deflate_copyright inflate_copyright z_errmsg zError zcalloc zcfree zlibVersion
    gzclose gzdopen gzeof gzerror gzflush gzgetc gzgets gzopen gzprintf gzputc gzputs
    gzread gzrewind gzseek gzsetparams gztell gzwrite
    inflate_blocks inflate_blocks_free inflate_blocks_new inflate_blocks_reset inflate_blocks_sync_point
    inflate_codes inflate_codes_free inflate_codes_new inflate_fast inflate_flush inflate_mask
    inflate_set_dictionary inflate_trees_bits inflate_trees_dynamic inflate_trees_fixed)
    target_compile_definitions(libzlib PRIVATE ${_zlib_bare_name}=z_${_zlib_bare_name})
endforeach()
