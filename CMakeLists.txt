# このリポジトリ独自の C コード。
# 対応する Kconfig が有効なビルド（＝そのドライバーを使うシールド）でだけコンパイルされる。
target_sources_ifdef(CONFIG_ZMK_KSCAN_PERIODIC_TEST app PRIVATE src/kscan_periodic_test.c)
