--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class-typed builtin parameter refuses a resource
--FILE--
<?php
// A parameter typed with a handle CLASS takes only that object: a stream
// resource is php's TypeError, not a quiet false.
$stream = fopen('php://memory', 'r+');
$calls = [
    'deflate_add' => fn() => deflate_add($stream, 'data'),
    'inflate_add' => fn() => inflate_add($stream, 'data'),
    'inflate_get_status' => fn() => inflate_get_status($stream),
    'hash_update' => fn() => hash_update($stream, 'data'),
    'xml_parse' => fn() => xml_parse($stream, '<a/>'),
    'curl_exec' => fn() => curl_exec($stream),
    'socket_close' => fn() => socket_close($stream),
    'finfo_file' => fn() => finfo_file($stream, __FILE__),
];
foreach ($calls as $label => $f) {
    try {
        var_dump($f());
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
// a resource where one is declared still works
var_dump(fwrite($stream, 'ok'));
--EXPECT--
deflate_add(): Argument #1 ($context) must be of type DeflateContext, resource given
inflate_add(): Argument #1 ($context) must be of type InflateContext, resource given
inflate_get_status(): Argument #1 ($context) must be of type InflateContext, resource given
hash_update(): Argument #1 ($context) must be of type HashContext, resource given
xml_parse(): Argument #1 ($parser) must be of type XMLParser, resource given
curl_exec(): Argument #1 ($handle) must be of type CurlHandle, resource given
socket_close(): Argument #1 ($socket) must be of type Socket, resource given
finfo_file(): Argument #1 ($finfo) must be of type finfo, resource given
int(2)
