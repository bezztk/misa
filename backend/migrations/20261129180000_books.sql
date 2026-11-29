CREATE TABLE books
(
    id             uuid PRIMARY KEY,
    title          text NOT NULL,
    author         text NOT NULL,
    epub_file_path text NOT NULL,
    cover_file_path text,
    chapter_index  integer NOT NULL DEFAULT 0 CHECK (chapter_index >= 0)
);
