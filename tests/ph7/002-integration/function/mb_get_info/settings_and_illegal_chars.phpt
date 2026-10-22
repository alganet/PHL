--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_get_info() reports the mbstring settings in force, the language's mail encodings, and the characters conversions substituted
--DESCRIPTION--
php's mb_get_info() answers every setting under "all", or the one $type
names, case-insensitively. http_input appears only once input has been
identified. The three mail rows follow the language. illegal_chars counts the
characters a conversion substituted this run: mb_convert_encoding(),
mb_scrub() and mb_parse_str() add to it. A type php does not know is a warning
and false. The function did not exist here.
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
var_export(mb_get_info()); echo "\n";
foreach (['internal_encoding', 'HTTP_OUTPUT', 'http_input', 'http_output_conv_mimetypes', 'mail_charset',
          'mail_header_encoding', 'mail_body_encoding', 'illegal_chars', 'encoding_translation', 'language',
          'detect_order', 'substitute_character', 'strict_detection', 'All'] as $t) {
    echo $t, ': ', json_encode(mb_get_info($t)), "\n";
}
var_dump(mb_get_info('nope'));
foreach (['ja', 'en', 'zh-tw'] as $l) { mb_language($l); echo $l, ' ', mb_get_info('mail_charset'), ' ', mb_get_info('mail_header_encoding'), ' ', mb_get_info('mail_body_encoding'), "\n"; }
mb_convert_encoding("a\xffb\xfe", 'UTF-8', 'UTF-8');
mb_convert_encoding("é€", 'ISO-8859-1', 'UTF-8');
mb_scrub("\xff\xfe");
echo 'illegal ', mb_get_info('illegal_chars'), "\n";
mb_substitute_character('none'); echo json_encode(mb_get_info('substitute_character')), "\n";
mb_substitute_character(0x2A); echo json_encode(mb_get_info('substitute_character')), "\n";
mb_internal_encoding('ISO-8859-1'); mb_http_output('UTF-8'); mb_detect_order(['UTF-8', 'ASCII']);
mb_parse_str('a=1', $r);
echo json_encode(mb_get_info()), "\n";
echo new ReflectionFunction('mb_get_info');
?>
--EXPECT--
array (
  'internal_encoding' => 'UTF-8',
  'http_output' => 'UTF-8',
  'http_output_conv_mimetypes' => '^(text/|application/xhtml\\+xml)',
  'mail_charset' => 'UTF-8',
  'mail_header_encoding' => 'BASE64',
  'mail_body_encoding' => 'BASE64',
  'illegal_chars' => 0,
  'encoding_translation' => 'Off',
  'language' => 'neutral',
  'detect_order' => 
  array (
    0 => 'ASCII',
    1 => 'UTF-8',
  ),
  'substitute_character' => 63,
  'strict_detection' => 'Off',
)
internal_encoding: "UTF-8"
HTTP_OUTPUT: "UTF-8"
http_input: null
http_output_conv_mimetypes: "^(text\/|application\/xhtml\\+xml)"
mail_charset: "UTF-8"
mail_header_encoding: "BASE64"
mail_body_encoding: "BASE64"
illegal_chars: 0
encoding_translation: "Off"
language: "neutral"
detect_order: ["ASCII","UTF-8"]
substitute_character: 63
strict_detection: "Off"
All: {"internal_encoding":"UTF-8","http_output":"UTF-8","http_output_conv_mimetypes":"^(text\/|application\/xhtml\\+xml)","mail_charset":"UTF-8","mail_header_encoding":"BASE64","mail_body_encoding":"BASE64","illegal_chars":0,"encoding_translation":"Off","language":"neutral","detect_order":["ASCII","UTF-8"],"substitute_character":63,"strict_detection":"Off"}
W: mb_get_info(): argument #1 ($type) must be a valid type
bool(false)
ja ISO-2022-JP BASE64 7bit
en ISO-8859-1 Quoted-Printable 8bit
zh-tw BIG-5 BASE64 8bit
illegal 5
"none"
42
{"internal_encoding":"ISO-8859-1","http_input":"UTF-8","http_output":"UTF-8","http_output_conv_mimetypes":"^(text\/|application\/xhtml\\+xml)","mail_charset":"BIG-5","mail_header_encoding":"BASE64","mail_body_encoding":"8bit","illegal_chars":5,"encoding_translation":"Off","language":"Traditional Chinese","detect_order":["UTF-8","ASCII"],"substitute_character":42,"strict_detection":"Off"}
Function [ <internal:mbstring> function mb_get_info ] {

  - Parameters [1] {
    Parameter #0 [ <optional> string $type = "all" ]
  }
  - Return [ array|string|int|false|null ]
}
