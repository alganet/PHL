--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include whose wrapper's stream_read() throws closes the stream without calling stream_close()
--FILE--
<?php
class Loader {
    public $context;
    private $calls = 0;
    function stream_open($path, $mode, $options, &$opened) { return true; }
    function stream_read($n) {
        if ($GLOBALS['throw']) {
            throw new Exception("read refused");
        }
        return $this->calls++ ? '' : '<?php echo "included\n";';
    }
    function stream_eof() { return $this->calls > 1; }
    function stream_close() { echo "stream_close\n"; }
    function stream_stat() { return []; }
    function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register('loader', Loader::class);
$throw = true;
try {
    require 'loader://one';
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}
echo "-- a clean include still closes\n";
$throw = false;
require 'loader://two';
?>
--EXPECT--
read refused
-- a clean include still closes
stream_close
included
