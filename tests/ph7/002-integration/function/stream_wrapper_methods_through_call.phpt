--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream wrapper's __call answers every wrapper method its class does not declare
--FILE--
<?php
class Store {
    public $context;
    private $pos = 0;
    function __call($method, $args) {
        echo "__call $method(", count($args), ")\n";
        switch ($method) {
            case 'stream_open': return true;
            case 'stream_read': $r = $this->pos ? '' : 'data'; $this->pos = 1; return $r;
            case 'stream_eof': return $this->pos > 0;
            case 'stream_write': return strlen($args[0]);
            case 'stream_stat': return ['size' => 4];
            case 'url_stat': return ['size' => 4];
            case 'stream_seek': case 'stream_flush': case 'stream_lock':
            case 'stream_truncate': case 'stream_metadata': case 'unlink':
            case 'mkdir': case 'dir_opendir': case 'dir_rewinddir': case 'dir_closedir':
                return true;
            case 'stream_tell': return 0;
        }
        return false;
    }
}
stream_wrapper_register('store', Store::class);
var_dump(file_get_contents('store://a'));
var_dump(file_exists('store://b'));
var_dump(unlink('store://c'));
var_dump(mkdir('store://d'));
var_dump(touch('store://e'));
$f = fopen('store://f', 'r+');
var_dump(fwrite($f, "abc"));
var_dump(fseek($f, 0));
var_dump(fflush($f));
var_dump(flock($f, LOCK_SH));
var_dump(ftruncate($f, 0));
var_dump(fstat($f)['size']);
var_dump(stream_set_blocking($f, true));
fclose($f);
$d = opendir('store://g');
var_dump(readdir($d));
rewinddir($d);
closedir($d);
?>
--EXPECT--
__call stream_open(4)
__call stream_stat(0)
__call stream_read(1)
__call stream_eof(0)
__call stream_read(1)
__call stream_eof(0)
__call stream_close(0)
string(4) "data"
__call url_stat(2)
bool(true)
__call unlink(1)
bool(true)
__call mkdir(3)
bool(true)
__call stream_metadata(3)
bool(true)
__call stream_open(4)
__call stream_write(1)
int(3)
__call stream_seek(2)
__call stream_tell(0)
int(0)
__call stream_flush(0)
bool(true)
__call stream_lock(1)
bool(true)
__call stream_truncate(1)
bool(true)
__call stream_stat(0)
int(4)
__call stream_set_option(3)
bool(false)
__call stream_close(0)
__call dir_opendir(2)
__call dir_readdir(0)
bool(false)
__call dir_rewinddir(0)
__call dir_closedir(0)
