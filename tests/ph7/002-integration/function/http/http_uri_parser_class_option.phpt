--TEST--
The http wrapper's uri_parser_class option picks php's parser, and an unparsable url fails with no reason of its own
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function attempt($parser, $url) {
    $context = stream_context_create(['http' => ['uri_parser_class' => $parser]]);
    try {
        var_dump(file_get_contents($url, context: $context));
    } catch (ValueError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
echo "-- names php does not register\n";
attempt('not-exists', 'http://127.0.0.1:1/');
attempt('uri\rfc3986\uri', 'http://127.0.0.1:1/');
attempt('\Uri\WhatWg\Url', 'http://127.0.0.1:1/');
attempt(5, 'http://127.0.0.1:1/');
echo "-- parse_url, the default\n";
attempt(null, 'http:///example.com');
attempt('parse_url', 'http://:80/');
echo "-- the ext/uri parsers refuse what they cannot read\n";
attempt(\Uri\Rfc3986\Uri::class, 'http://éxamplé.com');
attempt(\Uri\WhatWg\Url::class, 'http://a<b.org');
echo "-- fopen() too\n";
try {
    var_dump(fopen('http://127.0.0.1:1/', 'r', false, stream_context_create(['http' => ['uri_parser_class' => 'x']])));
} catch (ValueError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECTF--
-- names php does not register
ValueError: file_get_contents(): Provided stream context has invalid value for the "uri_parser_class" option
ValueError: file_get_contents(): Provided stream context has invalid value for the "uri_parser_class" option
ValueError: file_get_contents(): Provided stream context has invalid value for the "uri_parser_class" option
ValueError: file_get_contents(): Provided stream context has invalid value for the "uri_parser_class" option
-- parse_url, the default

Warning: file_get_contents(http:///example.com): Failed to open stream: operation failed in %s on line 5
bool(false)

Warning: file_get_contents(http://:80/): Failed to open stream: operation failed in %s on line 5
bool(false)
-- the ext/uri parsers refuse what they cannot read

Warning: file_get_contents(http://éxamplé.com): Failed to open stream: operation failed in %s on line 5
bool(false)

Warning: file_get_contents(http://a<b.org): Failed to open stream: operation failed in %s on line 5
bool(false)
-- fopen() too
fopen(): Provided stream context has invalid value for the "uri_parser_class" option
