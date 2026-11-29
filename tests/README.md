# Web installer tests

Run from the XTremum firmware checkout, with this site checked out at SITE:

    protoc -Iassets/protobuf --python_out=SITE/tests/pb assets/protobuf/*.proto
    node SITE/tests/rpc_test.mjs SITE SITE/tests/pb <python with protobuf> SITE/tests/reqs.hex
    node SITE/tests/e2e_test.mjs SITE dist/f7-C/flipper-z-f7-update-<version>.tgz

- `rpc_test.mjs` checks the hand-written protobuf code in `js/rpc.js` against Google's
  official library, built from the firmware's own `.proto` files, in both directions.
- `e2e_test.mjs` runs the installer (`js/install.js`) against a simulated Flipper with a real
  update bundle. It covers the normal install and the failure cases: locked, no SD card, wrong
  target, full SD card, write errors, damaged upload, refused update and bad files.

Nothing here replaces a test on a real Flipper.
