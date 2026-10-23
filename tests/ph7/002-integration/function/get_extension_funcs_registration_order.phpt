--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_extension_funcs() lists standard's and mbstring's functions in php's registration order, the late-added names included
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
/* Each extension lists its functions in php's registration order; these are
 * the names a hand-placed row once put out of it, with the neighbours php
 * gives them (lchown and lchgrp are left out: neither exists on Windows). */
$names = array(
    'standard' => array('register_shutdown_function', 'register_tick_function', 'unregister_tick_function',
        'highlight_file', 'getprotobynumber', 'is_uploaded_file', 'chgrp', 'chmod',
        'touch', 'clearstatcache', 'diskfreespace', 'realpath_cache_get', 'realpath_cache_size', 'sprintf',
        'link', 'mail', 'abs', 'version_compare', 'dl'),
    'mbstring' => array('mb_strimwidth', 'mb_convert_encoding', 'mb_convert_case', 'mb_output_handler',
        'mb_list_encodings', 'mb_encode_mimeheader', 'mb_decode_mimeheader', 'mb_convert_kana',
        'mb_convert_variables', 'mb_encode_numericentity', 'mb_send_mail', 'mb_get_info'),
);
foreach ($names as $ext => $list) {
    echo $ext, ': ', implode(' ', array_values(array_intersect(get_extension_funcs($ext), $list))), "\n";
}
--EXPECT--
standard: register_shutdown_function highlight_file getprotobynumber register_tick_function unregister_tick_function is_uploaded_file chgrp chmod touch clearstatcache diskfreespace realpath_cache_get realpath_cache_size sprintf link mail abs version_compare dl
mbstring: mb_output_handler mb_strimwidth mb_convert_encoding mb_convert_case mb_list_encodings mb_encode_mimeheader mb_decode_mimeheader mb_convert_kana mb_convert_variables mb_encode_numericentity mb_send_mail mb_get_info
