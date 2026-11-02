--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
include and stream_resolve_include_path() resolve a name through a stream wrapper's include_path entry
--INI--
phar.readonly=0
--FILE--
<?php
class Store {
    public $context;
    private $data = '';
    private $pos = 0;
    public function url_stat($path, $flags) {
        echo "url_stat $path $flags\n";
        if (str_contains($path, "boom")) {
            throw new Exception("stat refused $path");
        }
        return str_starts_with($path, "mem://bar/") && !str_contains($path, "missing")
            ? ['size' => 1] : false;
    }
    public function stream_open($path, $mode, $options, &$opened) {
        echo "stream_open $path $options\n";
        $this->data = '<?php echo "running ' . $path . '\n"; return 7;';
        return true;
    }
    public function stream_read($n) {
        $r = substr($this->data, $this->pos, $n);
        $this->pos += strlen($r);
        return $r;
    }
    public function stream_eof() { return $this->pos >= strlen($this->data); }
    public function stream_stat() { return []; }
    public function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register('mem', Store::class);
set_include_path('mem://foo' . PATH_SEPARATOR . 'mem://bar');
var_dump(include 'lib.php');
var_dump(include_once 'lib.php');
var_dump(stream_resolve_include_path('lib.php'));
echo "-- an include_once that resolves opens the name it resolved\n";
var_dump(include_once 'other.php');
echo "-- nothing answers: the _once forms ask twice\n";
var_dump(@include_once 'missing.php');
echo "-- url_stat throws\n";
try {
    include 'boom.php';
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}

echo "-- a phar entry\n";
$phar = sys_get_temp_dir() . '/phl_include_path_' . getmypid() . '.phar';
@unlink($phar);
$p = new Phar($phar);
$p['inc/hello.php'] = '<?php echo "hello from the archive\n"; return 5;';
$p->setStub('<?php __HALT_COMPILER();');
unset($p);
set_include_path('phar://' . $phar . '/inc');
var_dump(include 'hello.php');
var_dump(stream_resolve_include_path('hello.php') === 'phar://' . $phar . '/inc/hello.php');
unlink($phar);
?>
--EXPECT--
url_stat mem://foo/lib.php 2
url_stat mem://bar/lib.php 2
stream_open mem://bar/lib.php 82048
running mem://bar/lib.php
int(7)
url_stat mem://foo/lib.php 2
url_stat mem://bar/lib.php 2
bool(true)
url_stat mem://foo/lib.php 2
url_stat mem://bar/lib.php 2
string(17) "mem://bar/lib.php"
-- an include_once that resolves opens the name it resolved
url_stat mem://foo/other.php 2
url_stat mem://bar/other.php 2
stream_open mem://bar/other.php 65665
running mem://bar/other.php
int(7)
-- nothing answers: the _once forms ask twice
url_stat mem://foo/missing.php 2
url_stat mem://bar/missing.php 2
url_stat mem://foo/missing.php 2
url_stat mem://bar/missing.php 2
bool(false)
-- url_stat throws
url_stat mem://foo/boom.php 2
stat refused mem://foo/boom.php
-- a phar entry
hello from the archive
int(5)
bool(true)
