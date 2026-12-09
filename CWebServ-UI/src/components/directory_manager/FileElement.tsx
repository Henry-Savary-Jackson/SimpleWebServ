import { useContext, useEffect, useState } from "react"
import { backend_url, listDirectory, putFile, webroot, type FileData } from "../../utils/RequestUtils"
import FileTypeIcon from "./FileTypeIcon"
import { Button, Collapse, Form, Stack } from "react-bootstrap"
import RemoveFileButton from "./RemoveFileButton"
import AddFileButton from "./AddFileButton"
import { Check, ChevronRight, CrossIcon, Edit2Icon } from "lucide-react"
import "../css/FileIcon.css"
import "../css/Directory.css"
import { useAppSelector } from "../../redux/hooks"
import { traverseTree } from "../../redux/fileSlice"
import useFileTree from "../../hooks/useFileTree"
export default function FileElement({ path}: { path: string[] }) {

    const isRoot = path.length === 0

    const { addFiles, toggleChildren, renameFile } = useFileTree()
    const file = useAppSelector((state)=>traverseTree(state, path))
    const [name, setName] = useState((file && file.file_name) || "");
    const [isEdit, setIsEdit] = useState(false);
    if (!file) {
        return <></>
    }

    const colon_pos = file.mimetype ? file.mimetype.indexOf(";") : undefined;
    const mimetype = colon_pos && colon_pos != -1 ? file.mimetype.slice(0, colon_pos) : file.mimetype
    const date = new Date(file.mod_time * 1000)

    const path_str = `${webroot}/${path.join("/")}`

    console.log(path, path_str)
    return <Stack direction="vertical" gap={2}> <Stack className="file-line" direction="horizontal" gap={2}>


        {mimetype && <FileTypeIcon mimetype={mimetype} />}

        {isEdit && !isRoot ?
            <> <Form.Control
                type="text"
                value={name}
                onChange={(e) => { setName(e.target.value) }}
                id="newName" /><Button onClick={async (e) => {
                    setIsEdit(false);
                    if (name !== file.file_name) {
                        let new_file = await putFile(path_str, name)
                        renameFile(path, name, new_file.mod_time)
                    }
                }}><Check color="green" /></Button><Button onClick={(e)=>setIsEdit(false)}><CrossIcon color="red"/></Button></> : <span><a target="_blank" href={`${backend_url}/${path_str}`}>{file.file_name || ""}</a></span>
        }

        <span>{date.toLocaleString()}</span>

        {mimetype && mimetype === "DIR" && <Button onClick={async (e) => {
            toggleChildren(path)
            !file.showChildren && file.children && addFiles(path,await listDirectory(path_str))
        }}><ChevronRight className={file.showChildren ? "drop-down-active" : "drop-down-inactive"} size={30} /></Button>}

        {!isRoot && <RemoveFileButton filePath={path} />}

        {file.isDir && <AddFileButton path={path} />}

        {!isEdit && !isRoot && <Button onClick={(e) => { setIsEdit(true) }}><Edit2Icon size={30} /></Button>}
    </Stack>
        {file.children &&
            <Collapse in={file.showChildren}>
                <Stack style={{ paddingLeft: "10rem" }} className=".folder-cont">

                    {file.children.map((child) => <FileElement key={child.file_name} path={[...path, child.file_name]} />)}
                </Stack>
            </Collapse>}
    </Stack>
}
