# JSON and string-based file I/O

The former interpreter-only `json` module and `read_file`, `write_file`,
`file_exists` operations were retired with the VM. The old
[`json_fs.rn`](../examples/json_fs.rn) is a compatibility target, not a currently
runnable example. Native applications can read and write byte buffers using
[`fs` and `text`](stdlib-text.md).
