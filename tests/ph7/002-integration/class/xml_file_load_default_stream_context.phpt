--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
XML file loads hand a stream wrapper the default context when libxml has none
--EXTENSIONS--
dom
simplexml
--FILE--
<?php
class ShelfWrapper {
    public $context;
    public function stream_open($path, $mode, $options, &$opened_path) {
        $opts = $this->context ? stream_context_get_options($this->context) : 'no context';
        echo $path, ': ', json_encode($opts), "\n";
        return false;
    }
    public function url_stat($path, $flags) { return []; }
}
stream_wrapper_register('shelf', 'ShelfWrapper');

stream_context_set_default(['shelf' => ['row' => 'default']]);
@simplexml_load_file('shelf://one');
@(new DOMDocument())->load('shelf://two');

libxml_set_streams_context(stream_context_create(['shelf' => ['row' => 'libxml']]));
@simplexml_load_file('shelf://three');
@(new DOMDocument())->load('shelf://four');
?>
--EXPECT--
shelf://one: {"shelf":{"row":"default"}}
shelf://two: {"shelf":{"row":"default"}}
shelf://three: {"shelf":{"row":"libxml"}}
shelf://four: {"shelf":{"row":"libxml"}}
