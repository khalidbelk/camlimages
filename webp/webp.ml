external get_header : string -> int * int * bool * bool * int = "camlimages_webp_get_header"
external read_first_frame : string -> bytes = "camlimages_webp_read_first_frame"

let load fn _opts =
  let width, height, has_alpha, _has_animation, _format = get_header fn in
  let bytes = read_first_frame fn in
  if has_alpha then
    Images.Rgba32 (Rgba32.create_with width height [] bytes)
  else
    Images.Rgb24 (Rgb24.create_with width height [] bytes)

let check_header fn =
  try
    let width, height, _has_alpha, _has_animation, _format = get_header fn in
    Images.{ header_width = width;
             header_height = height;
             header_infos = [] }
  with
  | _ -> raise Images.Wrong_file_type

let () = Images.add_methods WebP
  { check_header = check_header;
    load = Some load;
    save = None;
    load_sequence = None;
    save_sequence = None}
