--TEST--
php://fd/N opens a duplicate of descriptor N, readable and writable, and refuses a malformed or unusable number
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--STDIN--
first line
second line
--FILE--
<?php
foreach (["php://fd/", "php://fd/x", "php://fd/1x", "php://fd/1 ", "php://fd/-1", "php://fd/9999999999", "php://fd/900"] as $u) {
    var_dump(fopen($u, "w"));
}
foreach (["PHP://FD/1", "php://fd/ 1", "php://fd/+1", "php://fd/01"] as $u) {
    $r = fopen($u, "w");
    var_dump(is_resource($r));
    fclose($r);
}
$o = fopen("php://fd/1", "w");
var_dump(fwrite($o, "via fd 1\n"));
$m = stream_get_meta_data($o);
var_dump($m['wrapper_type'], $m['stream_type'], $m['mode'], $m['uri']);
var_dump(fclose($o));
echo "fd 1 itself is still open\n";
$in = fopen("php://fd/0", "r");
var_dump(fgets($in));
var_dump(stream_isatty($in));
fclose($in);
var_dump(fgets(STDIN));
?>
--EXPECTF--

Warning: fopen(php://fd/): Failed to open stream: php://fd/ stream must be specified in the form php://fd/<orig fd> in %s on line %d
bool(false)

Warning: fopen(php://fd/x): Failed to open stream: php://fd/ stream must be specified in the form php://fd/<orig fd> in %s on line %d
bool(false)

Warning: fopen(php://fd/1x): Failed to open stream: php://fd/ stream must be specified in the form php://fd/<orig fd> in %s on line %d
bool(false)

Warning: fopen(php://fd/1 ): Failed to open stream: php://fd/ stream must be specified in the form php://fd/<orig fd> in %s on line %d
bool(false)

Warning: fopen(php://fd/-1): Failed to open stream: The file descriptors must be non-negative numbers smaller than %d in %s on line %d
bool(false)

Warning: fopen(php://fd/9999999999): Failed to open stream: The file descriptors must be non-negative numbers smaller than %d in %s on line %d
bool(false)

Warning: fopen(php://fd/900): Failed to open stream: Error duping file descriptor 900; possibly it doesn't exist: [9]: Bad file descriptor in %s on line %d
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
via fd 1
int(9)
string(3) "PHP"
string(5) "STDIO"
string(1) "w"
string(10) "php://fd/1"
bool(true)
fd 1 itself is still open
string(11) "first line
"
bool(false)
bool(false)
