import { useContext, useEffect, useState } from "react"
import { backend_url, listDirectory, webroot, type FileData } from "../../utils/RequestUtils"
import FileTypeIcon from "./FileTypeIcon"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Button, Collapse, Stack } from "react-bootstrap"
import RemoveFileButton from "./RemoveFileButton"
import AddFileButton from "./AddFileButton"
import {ChevronRight} from "lucide-react"
import "../css/FileIcon.css"
import "../css/Directory.css"
export interface UIFile extends FileData {
    full_path: string
    children: string[]
    showChildren : boolean
};

export default function FileElement({ path }: { path: string }) {

    const isRoot = path === webroot

    const { file_tree, addFiles , toggleChildren} = useContext(FileTreeContext)
    const file: UIFile = file_tree[path]
    if (!file) {
        return <></>
    }

    let colon_pos = file.mimetype ? file.mimetype.indexOf(";") : undefined;
    let mimetype = colon_pos && colon_pos != -1 ? file.mimetype.slice(0, colon_pos) : file.mimetype
    let date = new Date(file.mod_time * 1000)

    return <Stack  direction="vertical" gap={2}> <Stack className="file-line" direction="horizontal" gap={2}>

        {mimetype && <FileTypeIcon mimetype={mimetype} />}
        <span><a target="_blank" href={`${backend_url}/${file.full_path}`}>{file.file_name || "DIR"}</a></span>
        <span>{date.toLocaleString()}</span>
        {mimetype && mimetype === "DIR" && <Button onClick={async (e) => {
           toggleChildren(path)
            !file.showChildren && !file.children && addFiles(path, await listDirectory(path, ""))
        }}><ChevronRight className={file.showChildren ? "drop-down-active" : "drop-down-inactive" } size={30}/></Button>}
        {!isRoot && <RemoveFileButton filePath={path} />}
        {file.isDir && <AddFileButton path={path} />}
    </Stack>
        {file.children &&
            <Collapse in={file.showChildren}>
                <Stack style={{paddingLeft:"10rem"}} className=".folder-cont">

                    {file.children.map((child) => <FileElement path={`${path}/${child}`} />)}
                </Stack>
            </Collapse>}
    </Stack>
}
