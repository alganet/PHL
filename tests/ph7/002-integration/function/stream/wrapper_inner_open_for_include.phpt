--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include through php://filter or compress.zlib:// opens what they wrap for an include, so allow_url_include refuses a data:// one
--FILE--
<?php
class Source {
    public $context;
    private $data = '<?php return "from the wrapper";';
    private $pos = 0;
    public function stream_open($path, $mode, $options, &$opened) {
        echo "stream_open($path) for include: ", ($options & 0x80) ? "yes" : "no", "\n";
        return true;
    }
    public function stream_read($n) {
        $chunk = substr($this->data, $this->pos, $n);
        $this->pos += strlen($chunk);
        return $chunk;
    }
    public function stream_eof() { return $this->pos >= strlen($this->data); }
    public function stream_stat() { return []; }
    public function stream_set_option($option, $arg1, $arg2) { return false; }
}
stream_wrapper_register('source', 'Source');
set_error_handler(function ($no, $msg) {
    echo "  warning: ", strstr($msg . ' (include_path', ' (include_path', true), "\n";
    return true;
});

var_dump(include "php://filter/read=string.rot13/resource=data:text/plain,<?cuc erghea 1;");
var_dump(include "php://filter/resource=php://filter/resource=data:text/plain,x");
var_dump(include "compress.zlib://data:text/plain,<?php return 2;");

var_dump(include "php://filter/read=string.tolower/resource=source://a");
var_dump(file_get_contents("php://filter/read=string.tolower/resource=source://b"));
var_dump(file_get_contents("php://filter/read=string.rot13/resource=data:text/plain,abc"));
--EXPECT--
  warning: include(php://filter/read=string.rot13/resource=data:text/plain,<?cuc erghea 1;): Failed to open stream: operation failed
  warning: include(): Failed opening 'php://filter/read=string.rot13/resource=data:text/plain,<?cuc erghea 1;' for inclusion
bool(false)
  warning: include(php://filter/resource=php://filter/resource=data:text/plain,x): Failed to open stream: operation failed
  warning: include(): Failed opening 'php://filter/resource=php://filter/resource=data:text/plain,x' for inclusion
bool(false)
  warning: include(compress.zlib://data:text/plain,<?php return 2;): Failed to open stream: operation failed
  warning: include(): Failed opening 'compress.zlib://data:text/plain,<?php return 2;' for inclusion
bool(false)
stream_open(source://a) for include: yes
string(16) "from the wrapper"
stream_open(source://b) for include: no
string(32) "<?php return "from the wrapper";"
string(3) "nop"
