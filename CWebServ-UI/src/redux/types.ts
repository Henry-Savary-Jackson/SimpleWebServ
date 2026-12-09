import type { FileData } from "../utils/RequestUtils"

export interface UIFile extends FileData {
    children: UIFile[]
    showChildren: boolean
};

export interface FileAction {
    path: string[]
    files?: FileData[]
    filename?: string,
    mod_time?: number
};
