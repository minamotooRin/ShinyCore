# Content and persistence

Project validation, text metrics, CPU image data, streamed map chunks, settings and saves. File decoding belongs here; GPU upload and room publication belong to the host.

`resource_files.cpp` identifies a physical revision by normalized project path, resource type, file size and modification time. Names in the room manifest reference shared font bytes, image dimensions and audio duration. On room transitions, an unchanged revision is reused while per-name font metrics and image residency stay with their owners. The per-room `--profile` counters `room_font_reads` and `room_audio_probes` report reads while preparing that manifest.
