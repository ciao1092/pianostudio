project('pianostudio-client', 'c',
  version : '1.0.8',
  license : 'MIT',
  default_options : [
    'c_std=c11',
    'warning_level=2',
    'buildtype=release',
  ],
)

gnome = import('gnome')

build_config = configuration_data()
build_config.set_quoted('PIANOSTUDIO_VERSION', meson.project_version())
configure_file(output : 'build_config.h', configuration : build_config)

gtk_dep = dependency('gtk4', version : '>=4.10')
json_glib_dep = dependency('json-glib-1.0')
curl_dep = dependency('libcurl')
canberra_dep = dependency('libcanberra')

# Embedded app icon (available even before installation into the icon theme).
resources = gnome.compile_resources('pianostudio-client-resources',
  'packaging/pianostudio-client.gresource.xml',
  c_name : 'pianostudio',
  source_dir : 'packaging')

sources = files(
  'src/main.c',
  'src/app.c',
  'src/login_view.c',
  'src/day_view.c',
  'src/now_view.c',
  'src/fullscreen_view.c',
  'src/edit_view.c',
  'src/editor.c',
  'src/api_client.c',
  'src/config.c',
  'src/slots.c',
  'src/chime.c',
  'src/update_check.c',
)

executable('pianostudio-client', sources + resources,
  dependencies : [gtk_dep, json_glib_dep, curl_dep, canberra_dep],
  install : true,
)

install_data('packaging/pianostudio-client.desktop',
  install_dir : get_option('datadir') / 'applications')

install_data('packaging/pianostudio-client.png',
  install_dir : get_option('datadir') / 'icons' / 'hicolor' / '512x512' / 'apps')

# Wayland shells look up the icon by application id (net.ccond.pianostudio),
# so install the same artwork under that name too.
install_data('packaging/pianostudio-client.png',
  install_dir : get_option('datadir') / 'icons' / 'hicolor' / '512x512' / 'apps',
  rename : 'net.ccond.pianostudio.png')
