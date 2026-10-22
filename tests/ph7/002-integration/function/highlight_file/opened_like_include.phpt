--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
highlight_file(), php_strip_whitespace() and parse_ini_file() open the way include does
--DESCRIPTION--
php opens all three through its include opener (php_stream_open_for_zend). A
relative name is looked for along the include_path, and then beside the running
script. A URL wrapper needs allow_url_include, which is off by default. None of
them joins get_included_files(). PHL opened them as plain paths: a name found
only on the include_path failed, and a data: URL was read.
--FILE--
<?php
$base = sys_get_temp_dir() . '/phl_likeinc_' . getmypid();
@mkdir("$base/lib", 0777, true);
@mkdir("$base/run", 0777, true);
file_put_contents("$base/lib/h.php", '<?php echo 1;');
file_put_contents("$base/lib/c.ini", "a=1\n");
file_put_contents("$base/run/beside.ini", "b=2\n");
file_put_contents("$base/run/main.php", <<<'PHP'
<?php
set_error_handler(function ($n, $m) { echo "W: $m\n"; return true; });
// Only on the include_path.
set_include_path(dirname(__DIR__) . '/lib');
var_dump(strlen((string)highlight_file('h.php', true)) > 0);
var_dump(php_strip_whitespace('h.php'));
var_dump(parse_ini_file('c.ini'));
// Only beside the running script, the opener's last resort.
var_dump(parse_ini_file('beside.ini'));
// Not anywhere.
var_dump(parse_ini_file('missing.ini'));
var_dump(count(get_included_files()));
// A URL wrapper is refused without allow_url_include.
var_dump(parse_ini_file('data:,c=3'));
var_dump(highlight_file('data:,<?php 1;', true));
var_dump(php_strip_whitespace('data:,<?php 1;'));
PHP);
// Run from the lib-less parent, so neither file is in the working directory.
$cwd = getcwd();
chdir($base);
include "$base/run/main.php";
// Windows will not remove a directory that is some process's working directory.
chdir($cwd);
foreach (['lib/h.php', 'lib/c.ini', 'run/beside.ini', 'run/main.php'] as $f) {
    unlink("$base/$f");
}
rmdir("$base/lib");
rmdir("$base/run");
rmdir($base);
?>
--EXPECT--
bool(true)
string(13) "<?php echo 1;"
array(1) {
  ["a"]=>
  string(1) "1"
}
array(1) {
  ["b"]=>
  string(1) "2"
}
W: parse_ini_file(missing.ini): Failed to open stream: No such file or directory
bool(false)
int(2)
W: parse_ini_file(): data:// wrapper is disabled in the server configuration by allow_url_include=0
W: parse_ini_file(data:,c=3): Failed to open stream: no suitable wrapper could be found
bool(false)
W: highlight_file(): data:// wrapper is disabled in the server configuration by allow_url_include=0
W: highlight_file(data:,<?php 1;): Failed to open stream: no suitable wrapper could be found
W: highlight_file(): Failed opening 'data:,<?php 1;' for highlighting
bool(false)
W: php_strip_whitespace(): data:// wrapper is disabled in the server configuration by allow_url_include=0
W: php_strip_whitespace(data:,<?php 1;): Failed to open stream: no suitable wrapper could be found
string(0) ""
