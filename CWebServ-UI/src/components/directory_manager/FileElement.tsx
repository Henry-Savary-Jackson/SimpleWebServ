import { useContext, useEffect, useState } from "react"
import { backend_url, listDirectory, putFile, webroot, type FileData } from "../../utils/RequestUtils"
import FileTypeIcon from "./FileTypeIcon"
import { Button, Collapse, Form, Stack } from "react-bootstrap"
import RemoveFileButton from "./RemoveFileButton"
import AddFileButton from "./AddFileButton"
import { Check, ChevronRight, Cross, CrossIcon, Edit2Icon, X } from "lucide-react"
import "../css/FileIcon.css"
import "../css/Directory.css"
import { useAppSelector } from "../../redux/hooks"
import { traverseTree } from "../../redux/fileSlice"
import useFileTree from "../../hooks/useFileTree"
import useFileModal from "../../hooks/useFileModal"
import { AxiosError } from "axios"
import useAlerts from "../../hooks/useAlerts"
export default function FileElement({ path }: { path: string[] }) {

    const isRoot = path.length === 0

    const { addFiles, toggleChildren, renameFile } = useFileTree()
    const { addAlert } = useAlerts()
    const file = useAppSelector((state) => traverseTree(state, path))
    const { showModal } = useFileModal()
    const [name, setName] = useState((file && file.file_name) || "");
    const [isEdit, setIsEdit] = useState(false);
    if (!file) {
        return <></>
    }

    const colon_pos = file.mimetype ? file.mimetype.indexOf(";") : undefined;
    const mimetype = colon_pos && colon_pos != -1 ? file.mimetype.slice(0, colon_pos) : file.mimetype
    const date = new Date(file.mod_time * 1000)

    const path_str = `${webroot}/${path.join("/")}`

    // console.log(path, path_str)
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
                        try {
                            let new_file = await putFile(path_str, name)
                            renameFile(path, name, new_file.mod_time)
                        } catch (e) {
                            if (e instanceof AxiosError) {
                                addAlert(((e as AxiosError).response.data) as string, "ERROR")
                                return
                            }
                            addAlert(e, "ERROR")
                        }
                    }
                }}><Check color="green" /></Button><Button onClick={(e) => setIsEdit(false)}>
                    <X color="red" /></Button></> :

            <span><a target="_blank" href={`${backend_url}/${path_str}`}>{file.file_name || ""}</a></span>
        }

        <span>{date.toLocaleString()}</span>

        {mimetype && mimetype === "DIR" && <Button onClick={async (e) => {
            toggleChildren(path)
            !file.showChildren && file.children && listDirectory(path_str).then((files) => addFiles(path, files)).catch((e) => addAlert(e, "ERROR"))

        }}><ChevronRight className={file.showChildren ? "drop-down-active" : "drop-down-inactive"} size={30} /></Button>}

        {!isEdit && !isRoot && <Button onClick={(e) => { setIsEdit(true) }}><Edit2Icon size={30} /></Button>}

        {!isRoot && <Button onClick={(e) => { showModal(path.slice(0, -1), file.file_name) }}>Replace</Button>}

        {!isRoot && <RemoveFileButton filePath={path} />}

        {file.isDir && <AddFileButton path={path} />}

    </Stack>
        {file.children &&
            <Collapse in={file.showChildren}>
{/*  style={{ paddingLeft: "10rem" }}*/}
                <Stack  className="folder-cont">
                    {file.children.toSorted((a, b) => b.mod_time - a.mod_time).map((child) => <FileElement key={child.file_name} path={[...path, child.file_name]} />)}
                </Stack>
            </Collapse>}
    </Stack>
}
