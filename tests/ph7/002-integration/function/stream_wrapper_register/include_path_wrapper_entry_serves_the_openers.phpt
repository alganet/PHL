--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include_path entry that is a stream wrapper serves the use_include_path openers
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php resolves a relative name along the include_path for fopen(),
 * file_get_contents(), readfile(), file(), file_put_contents() and
 * SplFileObject alike, asking a WRAPPER entry's url_stat() quietly and opening
 * the URL that answered. A plain directory entry before it still wins. */
class Vars {
    public $context;
    private $name, $pos = 0;
    function url_stat($url, $flags) {
        $k = substr(parse_url($url, PHP_URL_PATH), 1);
        echo "[stat $k]";
        return isset($GLOBALS['vars'][$k]) ? ['size' => strlen($GLOBALS['vars'][$k])] : false;
    }
    function stream_open($url, $mode, $options, &$opened) {
        $this->name = substr(parse_url($url, PHP_URL_PATH), 1);
        echo "[open {$this->name} $mode]";
        if ($mode[0] == 'w') { $GLOBALS['vars'][$this->name] = ''; }
        return isset($GLOBALS['vars'][$this->name]);
    }
    function stream_read($n) {
        $r = substr($GLOBALS['vars'][$this->name], $this->pos, $n);
        $this->pos += strlen($r);
        return $r;
    }
    function stream_write($d) { $GLOBALS['vars'][$this->name] .= $d; return strlen($d); }
    function stream_eof() { return $this->pos >= strlen($GLOBALS['vars'][$this->name]); }
    function stream_stat() { return []; }
}
stream_wrapper_register('vars', 'Vars');
$dir = sys_get_temp_dir() . '/incwrap_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/both.txt", "plain\n");
$vars = ['a.txt' => "A\n", 'both.txt' => "wrapped\n"];
set_include_path($dir . PATH_SEPARATOR . 'vars://g');
echo "file_get_contents: ", file_get_contents('a.txt', true);
echo "readfile: "; readfile('a.txt', true);
echo "file: ", json_encode(file('a.txt', FILE_USE_INCLUDE_PATH)), "\n";
$h = fopen('a.txt', 'r', true);
echo "fopen: ", fgets($h);
echo "plain entry first: ", file_get_contents('both.txt', true);
echo "file_put_contents: "; var_dump(file_put_contents('a.txt', "new\n", FILE_USE_INCLUDE_PATH));
echo "  now: ", json_encode($vars['a.txt']), "\n";
echo "SplFileObject: ", (new SplFileObject('a.txt', 'r', true))->fgets();
echo "nowhere: "; var_dump(@file_get_contents('none.txt', true));
echo "without the flag: "; var_dump(@file_get_contents('a.txt'));
unlink("$dir/both.txt");
rmdir($dir);
--EXPECT--
file_get_contents: [stat a.txt][open a.txt rb]A
readfile: [stat a.txt][open a.txt rb]A
file: [stat a.txt][open a.txt rb]["A\n"]
[stat a.txt][open a.txt r]fopen: A
plain entry first: plain
file_put_contents: [stat a.txt][open a.txt wb]int(4)
  now: "new\n"
SplFileObject: [stat a.txt][open a.txt r]new
nowhere: [stat none.txt]bool(false)
without the flag: bool(false)
