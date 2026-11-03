--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The socket openers' $error_code and $error_message are reset before the dial and filled after the warning
--FILE--
<?php
/* stream_socket_client() and stream_socket_server() write 0 and "" into the
 * out-params before they dial; fsockopen() does not. Each fills them with the
 * failure only after its warning, so an error handler (or a trace) looking at
 * them from the warning sees the earlier values. */
set_error_handler(function ($n, $s) {
    $f = debug_backtrace()[1];
    $args = array_slice($f['args'], $f['function'] == 'fsockopen' ? 2 : 1, 2);
    echo "warning: $s\n  out-params then: ", json_encode($args), "\n";
    return true;
});
$calls = [
    'stream_socket_client' => fn(&$e, &$m) => stream_socket_client('nope://x', $e, $m),
    'stream_socket_server' => fn(&$e, &$m) => stream_socket_server('nope://x', $e, $m),
    'fsockopen' => fn(&$e, &$m) => fsockopen('nope://x', 1, $e, $m),
];
foreach ($calls as $name => $call) {
    $e = 'old';
    $m = 'old';
    var_dump($call($e, $m));
    /* (php leaves the code of a missing transport uninitialized: only the
     * message is pinned afterwards) */
    echo "  message after: ", $m, "\n";
}
--EXPECT--
warning: stream_socket_client(): Unable to connect to nope://x (Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?)
  out-params then: [0,""]
bool(false)
  message after: Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?
warning: stream_socket_server(): Unable to connect to nope://x (Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?)
  out-params then: [0,""]
bool(false)
  message after: Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?
warning: fsockopen(): Unable to connect to nope://x:1 (Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?)
  out-params then: ["old","old"]
bool(false)
  message after: Unable to find the socket transport "nope" - did you forget to enable it when you configured PHP?
